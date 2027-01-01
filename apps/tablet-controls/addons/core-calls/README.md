# Quicker core calls, a plugin of Tablet Controls

Lets the kernel switch the quicker calls between the processor cores on (`kern.tb321fu_ipi_auto`) at each login. What that is and what it brings: [Calls between the cores](../../../../docs/WHAT-WORKS.md#calls-between-the-cores).

**On after the installation, from the next login on.** Who switched it off in the panel keeps it off, also over a new installation. The switch in the kernel was measured on the tablet; this plugin was tried in 12 made-up cases on a Mac (`test/run.sh`, some seconds, nothing is installed), and since its repair on the tablet: it starts by itself after a restart, seen several times. It needs Tablet Controls and a kernel with that switch (image `0a8d2877` or newer).

- **Install:** `./install.sh` on the tablet, without root. It begins at the next login. The switch is in the panel, under Plugins; Remove there takes it away.
- **Installed before 2027-01-01?** Run `./install.sh` again. The old one wrote a start file with one word too many, so the program only printed its help and the quicker calls never went on. The old one also put the plugin there switched off: if you never switched it on, do that once in the panel.
- **If the tablet stops:** before it switches anything on, it leaves a mark on the disk, and takes it away after ten good minutes. A mark from another start means that one ended badly: it stays off and says so. A restart by force in these ten minutes counts, too. "Try again after a crash" on the plugin's page, or `core-calls again`, forgets it.
- **How it goes:** `"$HOME/Library/Application Support/Tablet Controls/Add-ons/Core Calls/core-calls" status`

Licence: BSD-2-Clause-Patent, as in each file.
