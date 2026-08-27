#[[
Loopback TCP interface for controlling recording and observing transport
state, intended for a Touch Portal plugin but usable by any local client.

Mirrors modules/scripting/mod-script-pipe: link against the Audacity
executable, which exports the transport API (ProjectAudioManager) that lives
in src/ rather than in any shared library.
]]

set( SOURCES
   CommandHandler.cpp
   CommandHandler.h
   ModuleMain.cpp
   Protocol.cpp
   Protocol.h
   TcpServer.cpp
   TcpServer.h
   TransportState.cpp
   TransportState.h
)

set( LIBRARIES
   PRIVATE
      Audacity
      rapidjson::rapidjson
      ws2_32
)

# The DLL name records which Audacity line it targets. Derived from Audacity's
# own version variables rather than hardcoded, so it tracks whatever tree this
# is grafted into -- and ".x" is honest about the compatibility rule, since
# ModuleManager::IsVersionCompatible only compares major and minor.
#
# This is the target name, not the directory name: modules/scripting's MODULES
# list holds directory names, which audacity_module_subdirectory() passes to
# add_subdirectory(), so the two are free to differ.
set( MODULE_NAME
   "mod-remote-control-${AUDACITY_VERSION}.${AUDACITY_RELEASE}.x" )

set( DEFINES
   PRIVATE
      # Same reason as mod-script-pipe: without this the wxWidgets debug.h
      # defines __WXDEBUG__, which emits link pragmas for the debug wx
      # libraries even in a Release build.
      wxDEBUG_LEVEL=0
)

audacity_module( ${MODULE_NAME} "${SOURCES}" "${LIBRARIES}"
   "${DEFINES}" "" )
