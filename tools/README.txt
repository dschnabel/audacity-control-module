mod-remote-control test tools
=============================

Before either script will connect:

  1. Copy mod-remote-control-3.7.x.dll into  C:\Program Files\Audacity\modules\
  2. Start Audacity, open  Edit > Preferences > Modules
  3. Set mod-remote-control-3.7.x from "New" to "Enabled"
  4. Restart Audacity

Step 3 matters. A module listed as "New" is discovered but never loaded --
Audacity requires an explicit opt-in before it will run third-party code. After
the restart the entry should read "Enabled"; if it reads "Failed", the module
did not load.


audacity-remote.bat
    Interactive. Keys:

        R      start recording
        S      stop
        Space  toggle
        G      get status
        Q      quit

    While it is running, click Record in Audacity's own toolbar. The event
    still shows up here, because the module reports what Audacity is actually
    doing rather than echoing back what it was told to do.


audacity-remote-selftest.bat
    Scripted check. Records for a few seconds, polls status throughout, and
    verifies the recording survives it. Needs a working recording device, and
    will disturb whatever is currently open in Audacity.


Both accept -Port if you changed /RemoteControl/Port, e.g.

    powershell -ExecutionPolicy Bypass -File audacity-remote.ps1 -Port 51001
