/**********************************************************************

  mod-remote-control

  @file ModuleMain.cpp
  @brief Module entry points and lifecycle.

  Exposing a control interface to other processes is a security-relevant
  choice, which is why the listener is bound to 127.0.0.1 and nothing else,
  and why Audacity requires the user to enable this module explicitly in
  Preferences before it ever loads.

**********************************************************************/

#include <cstdlib>
#include <memory>
#include <string>

#include <wx/log.h>
#include <wx/string.h>

#include "ModuleConstants.h"
#include "Prefs.h"

#include "CommandHandler.h"
#include "Protocol.h"
#include "TcpServer.h"
#include "TransportState.h"

namespace {

using namespace RemoteControl;

constexpr auto kModuleVersion = "0.1.0";
constexpr int kDefaultPort = 51000;

IntSetting RemoteControlPort { L"/RemoteControl/Port", kDefaultPort };

//! Bundles the three collaborators so their lifetimes stay tied together.
//! Declaration order matters on teardown: the server must stop before the
//! handler and state it points at go away.
struct Service final
{
   TransportState state;
   CommandHandler handler { state };
   TcpServer server;
};

std::unique_ptr<Service> gService;

std::string AudacityVersion()
{
   // audacity_module() compiles every module with -DAUDACITY_VERSION_STRING
   // set to the version of the Audacity it is built against, which is also
   // what DEFINE_VERSION_CHECK reports to the module loader.
   const wxString version { AUDACITY_VERSION_STRING };
   return version.ToUTF8().data();
}

unsigned short ResolvePort()
{
   // Environment first, so a second Audacity instance can be pointed at
   // another port for debugging without touching saved preferences.
   if (const auto text = std::getenv("AUDACITY_REMOTE_CONTROL_PORT")) {
      const auto value = std::atoi(text);
      if (value > 0 && value <= 65535)
         return static_cast<unsigned short>(value);
      wxLogMessage(
         "mod-remote-control: ignoring invalid "
         "AUDACITY_REMOTE_CONTROL_PORT=\"%s\"", text);
   }

   const auto value = RemoteControlPort.Read();
   if (value > 0 && value <= 65535)
      return static_cast<unsigned short>(value);

   return static_cast<unsigned short>(kDefaultPort);
}

void StartService()
{
   if (gService)
      return;

   auto service = std::make_unique<Service>();
   auto *const raw = service.get();

   // AudioIO::Init() runs after ModuleManager::Initialize(), so this can only
   // succeed from AppInitialized onwards -- never from ModuleInitialize.
   const auto subscribed = raw->state.Start([raw](const Status &status){
      raw->server.Broadcast(MakeTransportEvent(status));
   });
   if (!subscribed) {
      wxLogMessage(
         "mod-remote-control: AudioIO unavailable; not starting listener");
      return;
   }

   const auto port = ResolvePort();
   const auto greeting = MakeHello(AudacityVersion(), kModuleVersion);

   const auto started = raw->server.Start(
      port, greeting,
      [raw](const std::string &line, TcpServer::Reply reply){
         raw->handler.Handle(line, std::move(reply));
      });

   if (!started) {
      // A failed bind must never block startup or raise a dialog: Audacity
      // has to stay usable whether or not anything is listening.
      wxLogMessage(
         "mod-remote-control: %s", raw->server.LastError().c_str());
      raw->state.Stop();
      return;
   }

   gService = std::move(service);
   wxLogMessage(
      "mod-remote-control: listening on 127.0.0.1:%d", static_cast<int>(port));
}

void StopService()
{
   if (!gService)
      return;

   gService->server.Stop();
   gService->state.Stop();
   gService.reset();

   wxLogMessage("mod-remote-control: stopped");
}

} // namespace

DEFINE_VERSION_CHECK

extern "C" DLL_API int ModuleDispatch(ModuleDispatchTypes type)
{
   switch (type) {
   case AppInitialized:
      StartService();
      break;

   case AppQuiting:
   case ModuleTerminate:
      StopService();
      break;

   case ModuleInitialize:
      // Intentionally empty. mod-script-pipe starts its server here, but it
      // only needs ScriptCommandRelay; we need AudioIO, which does not exist
      // yet at this point in AudacityApp::OnInit.
      break;

   default:
      break;
   }

   return 1;
}
