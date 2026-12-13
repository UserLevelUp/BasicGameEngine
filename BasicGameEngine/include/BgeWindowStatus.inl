// defines: bge.ui.menu.status
// Included inside ActiveMenu. All reads of UI-owned project state and all
// window updates happen on the window thread, outside the snapshot locks.
static std::wstring lastResult=L"Ready | Alt+N for menu";

static std::wstring RendererLabel() {
    return BgeUsesDx12()?L"DX12":L"DX11";
}

static void ShowStatus() {
    auto text=lastResult;
    std::replace_if(text.begin(),text.end(),[](wchar_t c) {return c<L' ';},L' ');
    if (text.size()>60) text=text.substr(0,57)+L"...";
    if (!GameCreator::players.empty())
        text+=L" | Players: "+std::to_wstring(GameCreator::players.size());
    if (g_isController && Dock::Count()) text+=L" | Docked: "+std::to_wstring(Dock::Count());
    if (CurrentProcessOwnsGameLoop()) {
        text+=L" | "+RendererLabel();
        std::unique_lock<std::mutex> lock(ballConfigMutex,std::try_to_lock);
        if(lock) {
            if (GameplayOwnsInputLocked()) text+=L" | Game";
            else text+=g_ballAnimationRunning?L" | Preview":L" | Edit";
            if (g_objectSelectionActive && g_objectSlots[g_selectedObjectSlot].visible)
                text+=L" | Object "+std::to_wstring(g_selectedObjectSlot+1);
        }
    }
    else if (CurrentProcessOwnsSoundLoop()) {
        text+=L" | Sound slot "+std::to_wstring(g_activeSoundSlot+1);
        std::unique_lock<std::mutex> audio(g_playbackMutex,std::try_to_lock);
        if(audio) text+=g_currentWav.empty()?L" | Idle":L" | WAV loaded";
    }
    else if (!g_isController) {
        const auto role=ArtifactIndexForRole(g_workerName);
        if (role>=0) text+=L" | "+std::wstring(kControllerArtifacts[role].displayName);
    }
    statusBarMgr.SetStatusText(text);
}

static void Report(bool ok,const std::wstring& message) {
    lastResult=(ok?L"":L"Failed: ")+message;
    ShowStatus();
    CompactResult(ok,lastResult);
}

static void RefreshPlayerTitle() {
    if (!g_levelFile.empty()) { LevelRuntime::caption();return; }
    if (g_footfall) {
        std::wstring caption=L"Footfall | "+RendererLabel();
        {
            std::lock_guard<std::mutex> guard(ballConfigMutex);
            auto f=FootHost::live.frame;
            if (f) caption+=f->contact.history.plate.pressed?L" | Door open":L" | Door closed";
        }
        static std::wstring old;
        if (caption!=old && SetWindowTextW(g_hWnd,caption.c_str())) old=caption;
        return;
    }
    std::wstring state;
    {
        std::unique_lock<std::mutex> lock(ballConfigMutex,std::try_to_lock);
        if (!lock || g_breakableRockFieldState.layout.empty()) return;
        if (g_vectorShipState.gameOver) state=L"Game over - Enter to restart";
        else if (g_titleScreenActive) state=L"Ready - Enter to play";
        else if (!g_ballAnimationRunning) state=L"Paused";
        else {
            state=L"Playing";
            if (auto wave=FindBgeCounterMutable(g_breakableRockFieldState.waveCounter))
                state+=L" | Wave "+std::to_wstring(wave->value);
        }
    }
    auto title=g_playerRuntimeTitle+L" | "+state+L" | "+RendererLabel();
    static std::wstring previous;
    if (title!=previous && SetWindowTextW(g_hWnd,title.c_str())) previous=title;
}

void Tick() {
    if (g_playerRuntimeMode) { RefreshPlayerTitle(); return; }
    if (!statusBarMgr.GetHandle()) return;
    int count=-1;
    if (g_sharedData && g_coordMutex) {
        CoordLock guard(g_coordMutex,0);
        if (guard.locked()) count=g_sharedData->instanceCount;
    }
    if (count>=0) statusBarMgr.UpdateInstanceCount(count);
    auto& players=GameCreator::players;
    std::wstring closed;
    bool ok=true;
    for (auto it=players.begin();it!=players.end();) {
        if (WaitForSingleObject(it->process.get(),0)==WAIT_TIMEOUT) { ++it; continue; }
        DWORD code=0;
        ok=GetExitCodeProcess(it->process.get(),&code) && code==0;
        closed=it->name+(ok?L" closed":L" exited with an error");
        it=players.erase(it);
    }
    if (closed.empty()) ShowStatus();
    else {
        Report(ok,closed);
        SetCommandStatus(closed);
    }
}
