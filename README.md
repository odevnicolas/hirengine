# hirEngine

![hirEngine](arte/banner.png)

A Cheat Engine-style trainer for jailbroken PS5 consoles. Hold **L3 + R3** inside any offline game, search for a number you
see on screen (money, health, ammo), and change it or freeze it. Everything happens **on the console, with the DualSense**: no
phone, no PC and no web page.

![The menu: home, search, results and cheats](docs/menu.png)

> [!WARNING]
> **Test version.** It has only been used on one PS5, on firmware **14.23**. It changes the memory of a running game: a wrong
> value can crash the game or damage its save, so back up what matters first. Use it at your own risk, and only in **offline,
> single-player** games. **Do not sign in to PSN** on a jailbroken console.

The menu and the app are in **Brazilian Portuguese**. This page gives the names as they show on screen, with their meaning.

## Contents

- [What it does](#what-it-does)
- [What has been tested](#what-has-been-tested)
- [What you need](#what-you-need)
- [How to install](#how-to-install)
- [How to use it](#how-to-use-it)
- [Buttons](#buttons)
- [Something went wrong?](#something-went-wrong)
- [What it changes on the console](#what-it-changes-on-the-console)
- [How it works](#how-it-works)
- [Building](#building)
- [Credits](#credits)
- [License](#license)

## What it does

| Feature | |
|---|---|
| **Search** | Finds a number in the game's memory. Whole numbers and fractions, in 1, 2, 4 and 8 bytes, Float and Double, or all of the likely ones at once ("Automático"). |
| **Narrow down** | Exact value, went up, went down, changed or did not change since the last search, with undo. |
| **Change** | Writes a new value into the game right away. |
| **Freeze** | Keeps the value there: the game can no longer change it. |
| **My cheats** | A list with name and icon for each value found, up to 64 per game, kept between sessions. |
| **Permanent addresses** | Results in **green** belong to the game's own program: they are found again by themselves when the game restarts. |
| **App under Media** | An icon on the home screen that turns hirEngine on, without sending the file again. |

![The app under Media](docs/app.png)

The pictures come from the PC tests, with a made-up game.

## What has been tested

| | On the console (14.23) |
|---|---|
| Opening the menu over a game | Works |
| Finding the game and searching for values | Works |
| Changing values | Works |
| The menu's new look, in the style of GTA's mod menus | Only tested on a PC |
| The app under Media | Only tested on a PC |
| Other firmwares | Not tested. The tools it uses know firmwares up to 14.42 |

## What you need

- A jailbroken PS5 with an ELF loader on port **9021**.
- For the app under Media: homebrew apps opening normally (kstuff on).

## How to install

1. Get `hirEngine.elf` from [**Releases**](https://github.com/odevnicolas/hirengine/releases), or [build it](#building).
2. Turn on the PS5, run the jailbreak and stay on the **home screen**, with no games open.
3. Send the file to the PS5's IP address, port **9021**, with the program you already use to send payloads. On Linux or macOS,
   the terminal works too:

   ```sh
   nc PS5_IP 9021 < hirEngine.elf
   ```

4. Wait for two notifications: **"hirEngine instalado!"** (installed) and **"hirEngine ligado!"** (on). It can take up to a
   minute.

To update, send the new version over the old one.

### Turning it on again

| When | What to do |
|---|---|
| hirEngine is off, or was closed | Open the **hirEngine** icon under **Media**. It turns itself on. |
| The PS5 woke up from rest mode | Usually nothing. If the menu doesn't open, open the icon. |
| The PS5 was **turned off or restarted** | Run the jailbreak again, as always. The system also forgets where the icon's app is, so one of the options below is needed. |

After a full restart, any one of these brings the icon back:

- **ShadowMountPlus:** the app is in `/data/homebrew`, one of the folders it attaches by itself. If you already use it, there
  should be nothing else to do.
- **An automatic payload loader:** add `hirEngine.elf` to its list, after the jailbreak's own files.
- **By hand:** send `hirEngine.elf` once.

## How to use it

Example: you have **500** coins and want more.

1. In the game, hold **L3 + R3** for 1 second. The game stops getting the buttons while the menu is open.
2. **Buscar valor** (search) → **Valor** (value) → type `500` → **Buscar**. There will be thousands of results. That's normal.
3. Close the menu, spend or earn some coins, and open it again. You now have, say, **450**.
4. **Valor** → `450` → **Próxima busca** (next search). Repeat until only a few are left. With 5 or fewer, the results open by
   themselves.
5. Choose the result. Its page has:
   - **Mudar valor** (change value): writes the number once;
   - **Ativo** (active): freezes it;
   - **Mudar nome** (change name): so you can recognize it later;
   - **Excluir** (delete).

**When you don't know the number** (a health bar, for example), start with a guess of its value. From the second search on,
**Tipo de busca** (search type) offers **Aumentou** (went up), **Diminuiu** (went down), **Mudou** (changed) and **Não mudou** (did
not change).

**When the game restarts**, values in green come back by themselves, turned off. The others show **"procurar de novo"** (search
again), because the game put them somewhere else: search again and give the new one the same name, and it takes the old one's place.

**Fractions:** use the comma, as in `87,5`. Health is often a fraction even when the game shows a whole number, and the
"Automático" type looks for both.

## Buttons

| Button | In the menu |
|---|---|
| **L3 + R3** (1 second) | Opens and closes the menu |
| **↑ ↓** | Moves |
| **← →** | Changes an option, or jumps 10 rows in long lists |
| **✕** | Selects; on the list of cheats, turns it on or off |
| **○** | Goes back; on the first screen, closes |
| **□** | On the list of cheats, changes the value; on the keypad, erases |
| **△** | On the list of cheats, opens its options |
| **OPTIONS** | Searches; on the keypad, OK |

## Something went wrong?

| What you see | What to do |
|---|---|
| The menu doesn't open | Wait for **"hirEngine ligado!"** before opening the game, then hold L3 + R3 with the game on screen. |
| "feche o jogo por alguns segundos" | The menu can only be put in place with no game open. Close it and wait for the notification. |
| "Jogo não encontrado" (game not found) | Wait 10 seconds. If it stays, send the log in an issue. |
| "O PS5 não deixou mudar esse valor" | The console refused that address; the reason comes after it. Try another result. |
| "O hirEngine não responde" | Open the icon under Media to turn it on again. |
| "O PS5 não está desbloqueado" | The ELF loader on port 9021 did not answer. Run the jailbreak again. |
| The icon doesn't open after a restart | See [Turning it on again](#turning-it-on-again). |
| You also use [Veyra Manager](https://github.com/odevnicolas/veyra-manager) | Send Veyra Manager **first**, then hirEngine. |

To report a bug, open an [**issue**](https://github.com/odevnicolas/hirengine/issues) with:

- your firmware and the jailbreak you use;
- the game, what you did, what you expected and what happened;
- the file `/data/hirengine/log.txt`, which you can get over FTP.

The log shows game names and system messages. **Read it before posting it.**

## What it changes on the console

- **`/data/hirengine`**: the menu's pictures, your cheats and the log.
- **`/data/homebrew/PPSA97244`**: the app.
- **The icon under Media**: its files in `/user/app/PPSA97244` and `/user/appmeta/PPSA97244`, and the empty folder
  `/system_ex/app/PPSA97244`, where the app is attached until the PS5 restarts.
- **The menu**: nothing on the system's disk. It runs in the home screen's memory and is gone when the PS5 restarts.
- **The game**: only its memory, only the values you choose. No game file is touched. What the game then saves is up to the game.

**On your network:** nothing. hirEngine listens on port 8098 only for the console itself, and sends nothing to the internet.

### How to remove it

1. Delete the icon under Media, like any other app.
2. Restart the PS5 and, over FTP, delete the folders `/data/hirengine` and `/data/homebrew/PPSA97244`.

## How it works

```
 app under Media ──(the .elf inside it)──► ELF loader, port 9021
        │                                        │ starts
        │ is it on?                              ▼
        └────────────────────────────────►  service (cheats.c)  ──► game's memory: search, change, freeze
                                             ▲   │ puts in
                              what was asked │   ▼
                                           menu (modulo.c), inside the home screen's process
                                           draws over the game and reads the DualSense
```

- **Reading** goes through the console's own debug call (mdbg), and only in memory that the game itself may read and write.
  From firmware 14.00, some code pages are guarded and touching them the wrong way restarts the console; they are never read.
- **Writing:** from firmware 8.40, that same call no longer writes. hirEngine follows the process's page tables to the physical
  address and checks every step: present, writable, not guarded, and with the same bytes that reading shows.
- **The menu** is made of the home screen's own widgets, in the layer the system keeps above the game.
- **The first search** keeps up to 32 million places on the console's disk. The next ones only go through those.

## Building

You need [Docker](https://www.docker.com/) and, on Windows, Git Bash. The first time takes a while, because it downloads the
tools.

```sh
bash build.sh          # out/hirEngine.elf
bash test.sh           # everything below, at the same time
bash test.sh controle  # the menu, by a made-up controller, on a real process that stands for the game
bash test.sh motor     # searching, changing, freezing, and a new version over an old one
bash test.sh app       # installing the app, and how it turns hirEngine on
bash test.sh tela      # draws the app's screen in every state (after build.sh)
```

The tests save the screens to `out/`.

| File or folder | What is in it |
|---|---|
| `cheats.c` | The service: searches, changes, freezes and answers the menu and the app |
| `console_ps5.h`, `paginas.h`, `escolher.h` | The console's side: which process is the game, its memory, reading and writing |
| `menu.h` | The menu: every screen and what each button does. Nothing of the console in it |
| `modulo.c`, `entrada.h`, `entrar.h` | The part that goes into the home screen, and how it gets there |
| `instalar.h` | Installs the app and its icon |
| `app/` | The app under Media (C++) |
| `arte/`, `icones/` | Banner, logo and the menu's icons, with the script that draws them |
| `testes/` | The made-up console, game and controller |
| `terceiros/` | Code from other projects |
| `docker/` | The build tools |

## Credits

hirEngine exists thanks to those who opened the way:

- [AniketosHEN](https://github.com/xS3Cx/AniketosHEN) and [onionHEN](https://github.com/aydencharles/onionHEN): how to get into the home
  screen, draw over a game and keep the controller from it, and the notes on reading a game's memory.
- [ps5debug-NG](https://github.com/Pharaoh2k/ps5debug-NG) and [MemDBG](https://github.com/seregonwar/MemDBG): what changed in firmware 14.00, and how to write from firmware 8.40 on.
- [ps5-homebrew-ui](https://github.com/BlackBearRevived/ps5-homebrew-ui), by BlackBearReloaded: the app's interface and sounds.
- [LiveShell](https://github.com/ZiZc3/LiveShell), by ZiZc3, and [ps5upload](https://github.com/phantomptr/ps5upload), by phantomptr: how to
  install an app from a folder.
- [PS5 Themes](https://github.com/Blaze414/ps5-theme), by Blaze414: the base of the app.
- [ShadowMountPlus](https://github.com/drakmor/ShadowMountPlus), by drakmor: where apps live so that they come back after a restart.
- [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk) and [elfldr](https://github.com/ps5-payload-dev/elfldr), by John Törnblom and
  ps5-payload-dev.
- [Cheat Engine](https://www.cheatengine.org/), by Dark Byte: the idea.

The libraries and their licenses are in the [third-party notices](THIRD_PARTY.md).

## License

[GPL-3.0-or-later](LICENSE). No warranty of any kind.

A fan project, not affiliated with Sony, Rockstar Games or Cheat Engine. "PlayStation" and "PS5" are trademarks of Sony Interactive
Entertainment. No Sony files come with hirEngine.
