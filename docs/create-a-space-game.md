# Make Orbit Rush with the keys you fly with

Start with four drifting rocks. Add a fifth one closer to the ship, launch the game, and see whether you can clear the opening wave. You can do it all from the Windows menus in BasicGameEngine.

Use a build that includes [PR #30](https://github.com/UserLevelUp/BasicGameEngine/pull/30). In the compact workspace, **Alt+N** opens the menu.

## Build the first wave

1. Choose **New Space Rocks** on the controller or **File → New Game**. Keep **Orbit Rush** as the title and **Classic** as the rock speed.
2. Check **Filled shapes** and leave **Include a saucer** checked.
3. Press **Alt+L** or click **Edit layout**. The gold ring points straight up. The cyan ship shows which way you are aiming.
4. Tap **D** twice to aim toward two o'clock. Tap **S** to move to the inner ring. Press **Space** once. The counter should read **5 ROCKS**.

![Orbit Rush in New Game with the fifth rock selected on the inner ring](orbit/orbit-layout.png)

If you miss a turn, **Reset layout** restores the original four rocks and points the cursor up. You can also click a dot to place or remove a rock. The editor accepts two to six rocks and rejects positions too close to another rock.

## Fly it

Press **Enter** with the map focused, or click **Save & Play**. A separate player window opens. Press **Enter** in that window to begin. Look for the extra rock above and to the right of the ship. The rocks start moving right away.

![The running DX12 game with five moving rocks, a saucer, three lives and the wave counter](orbit/orbit-play.png)

| Key | In the layout | In the player |
| --- | --- | --- |
| A / D or ← / → | Aim left or right | Turn left or right |
| W / ↑ | Select the outer ring | Thrust forward |
| S / ↓ | Select the inner ring | Reverse |
| Space | Place or remove a rock | Fire |
| Enter | Save and open the player | Start from the title screen |

Try clearing the inner rock first. The pieces split, so leave room to turn.

## Change one thing and play again

Close the player window. In the editor, choose **Game → Edit Layout**. Press **→ → ↓ Space** to remove the rock you just added. Click **Save**, then **Game → Play Orbit Rush** to compare the two openings. **Game → Game Settings** also lets you change speed, switch to outlines, or turn off the saucer. Each player starts from the saved version it opened.

## Share it

The default folder is **Documents → BasicGameEngine → Games**. The dialog shows the actual location. New games with the same title get numbered filenames. Editing an existing project updates its file, so make a copy first if you want to keep both versions.

Share [Game-Orbit-Rush.commands](orbit/Game-Orbit-Rush.commands) with the steps above. Readers can save a local copy and choose **File → Open Game**, then **Save & Play**. They need a compatible BGE build. The editor understands the Space Rocks projects it generates. A hand-edited command script may still run in the engine but will fail the editor's format check.

### Starting from a source build

After building the solution for Debug x64, run this from the repository folder in PowerShell.

```powershell
.\BasicGameEngine\x64\Debug\BasicGameEngine.exe --worker bge.game-loop --session creator
```

DirectX 12 is the default. Add `--renderer dx11` to use DirectX 11.
