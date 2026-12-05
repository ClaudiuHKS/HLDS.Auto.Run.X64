# HLDS.Auto.Run.X64
* https://forums.alliedmods.net/showthread.php?p=2847487 (see on **AlliedModders**).
* Helps running `HLDS.exe` or `SRCDS.exe` as a **Windows service**.

This program allows you to:
- Run `hlds.exe` or `srcds.exe` in session **0** (as **SYSTEM** account) on **Windows** and **Windows Server** operating systems.
- Run `hlds.exe` or `srcds.exe` without any user interaction and completely hidden from the Desktop.
- Watch for `hlds.exe` or `srcds.exe` and start it automatically when it shuts down unexpectedly.
- Run `hlds.exe` or `srcds.exe` when the computer starts, even if **Administrator** or any other user hasn't logged in yet.
- Always automatically update `hlds.exe` or `srcds.exe` before attempting to start it up with `SteamCMD` **(optional)**.
- All users, including **Administrator**, can be then <ins>logged out safely</ins> from the machine **freeing** a lot of CPU and RAM.

Downsides or flaws:
- Only useful for computers that run **one** `hlds.exe` or `srcds.exe` instance.
- Will cause `hlds.exe` or `srcds.exe` run without a visible window and without any kind of user interaction.

Usage (**RUN** from an **ELEVATED** `Command Prompt` or `Terminal`):

    HLDS.Auto.Run.X64.EXE --i    :  Install (AUTORUN @ BOOT) and START now.
    HLDS.Auto.Run.X64.EXE --i-ns :  Install (AUTORUN @ BOOT) WITHOUT starting now.
    HLDS.Auto.Run.X64.EXE --u    :  STOP and REMOVE the service.

    HLDS.Auto.Run.X64.EXE /q --i    :  Install (AUTORUN @ BOOT) and START now  (without 'PRESS A KEY TO EXIT' prompt).
    HLDS.Auto.Run.X64.EXE /q --i-ns :  Install (AUTORUN @ BOOT) WITHOUT starting now  (without 'PRESS A KEY TO EXIT' prompt).
    HLDS.Auto.Run.X64.EXE /q --u    :  STOP and REMOVE the service  (without 'PRESS A KEY TO EXIT' prompt).

Configure `HLDS.Auto.Run.X64.INI` before installing the program as a **Windows service**!

If using this program, `hlds.exe` or `srcds.exe` will be completely hidden from the Desktop and will fully lack user interaction.

Install and use **openHLSW** to still be able to access your server's `console` and `chat` via **RCON** login.
- https://forums.alliedmods.net/showthread.php?t=353309
- https://github.com/DennisPohlmann/openHLSW
- https://github.com/DennisPohlmann/openHLSW/releases
- https://github.com/DennisPohlmann/openHLSW/releases/download/v0.10.1/openhlsw-v0.10.1-windows-x64.msi

Download & install the prerequisites if willing to download the `PORTABLE` edition:
- https://aka.ms/vc14/vc_redist.x86.exe
- https://aka.ms/vc14/vc_redist.x64.exe

Further thing(s) you can do:
- Update "processor scheduling" on your hosting Windows PC to prioritize background services (if apps. no longer used).
<img width="1051" height="808" alt="winbsperf" src="https://github.com/user-attachments/assets/aab13634-f37b-473a-804e-46854a6b5b5e" />
