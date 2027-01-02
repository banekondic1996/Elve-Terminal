# <img width="82" height="auto" alt="Elve Terminal EE" src="https://github.com/user-attachments/assets/b3ade798-01fe-4f30-96b2-aa524476716c" /> Elve Terminal (Qt based)
**Demonstration video** - <a href='https://www.youtube.com/watch?v=pjWb9IDcWO0'>Link</a><br><br>
This is just vibe coded Terminal that i made for personal usage. <br>

**Why i made this?**<br>
Well cause I'm annoyed with copy+c copy+v and tracking clipboard history of commands all the time,
so i made this terminal. <br> It's just testing version that will be used in my linux desktop enviroment I'm making.
It won't use electron. <br>
You just click command from history tab and it gets executed, or you right click to paste it into input.<br>
It's just for Linux, but can be built for Windows <br> <br>
**Why is it better then others?**<br>
-Eaiser to execute previous commands from history<br>
-Eaiser to clear input<br>
-Quick password button<br>
-Install based on selection<br>
-GUI control for aliases<br>
-Ram usage around 70Mb, better then KDE Konsole<br>
-It auto adds sudo to pacman, apt-get. Cause WHY NOT? Why just warn me i need sudo and waste my time... (broken currently)</br>

**To fix:** <a href='TOFIX.md'>Link</a><br>

**Build**

Arch (Qt 6):

    sudo pacman -S --needed base-devel cmake qt6-base qt6-svg qtermwidget ttf-jetbrains-mono

Ubuntu 25.04 (Qt 6):

    sudo apt install build-essential cmake qt6-base-dev qt6-svg-dev libqtermwidget6-2-dev libutf8proc-dev fonts-jetbrains-mono

Then:

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build -j
    ./build/elve-terminal
    ctest --test-dir build          # history and alias file handling
    sudo cmake --install build      # optional: binary, menu entry, icons


**Discord server for requests/reporting bugs** - <a href="https://discord.gg/6PP5uqha">Discord</a> <br><br>
**Download** - <a href="https://github.com/banekondic1996/Elve-Terminal/releases/tag/1.0">Link</a> <br><br>
<img width="1154" height="733" alt="image" src="https://github.com/user-attachments/assets/c444cbd5-c067-4058-b745-5c50df78143c" />

