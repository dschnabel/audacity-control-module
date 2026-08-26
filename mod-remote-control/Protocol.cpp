/**********************************************************************

  mod-remote-control

  @file Protocol.cpp

**********************************************************************/

#include "Protocol.h"

#include <rapidjson/document.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>

namespace RemoteControl {

namespace {

using Buffer = rapidjson::StringBuffer;
using Writer = rapidjson::Writer<Buffer>;

void WriteStatusFields(Writer &writer, const Status &status)
{
   writer.Key("recording");
   writer.Bool(status.recording);
   writer.Key("playing");
   writer.Bool(status.playing);
   writer.Key("paused");
   writer.Bool(status.paused);
}

} // namespace

Request ParseRequest(const std::string &line)
{
   Request request;

   rapidjson::Document document;
   document.Parse(line.c_str(), line.size());

   if (document.HasParseError()) {
      request.error = "malformed JSON";
      return request;
   }
   if (!document.IsObject()) {
      request.error = "expected a JSON object";
      return request;
   }

   // `id` is optional, but if present it must be an integer -- silently
   // coercing a string or float would make replies impossible to correlate.
   if (const auto it = document.FindMember("id"); it != document.MemberEnd()) {
      if (!it->value.IsInt64()) {
         request.error = "\"id\" must be an integer";
         return request;
      }
      request.id = it->value.GetInt64();
      request.hasId = true;
   }

   const auto it = document.FindMember("cmd");
   if (it == document.MemberEnd()) {
      request.error = "missing \"cmd\"";
      return request;
   }
   if (!it->value.IsString()) {
      request.error = "\"cmd\" must be a string";
      return request;
   }

   request.cmd.assign(it->value.GetString(), it->value.GetStringLength());
   request.valid = true;
   return request;
}

std::string MakeHello(
   const std::string &audacityVersion, const std::string &moduleVersion)
{
   Buffer buffer;
   Writer writer(buffer);

   writer.StartObject();
   writer.Key("event");
   writer.String("hello");
   writer.Key("protocol");
   writer.Int(1);
   writer.Key("audacity");
   writer.String(audacityVersion.c_str(), audacityVersion.size());
   writer.Key("module");
   writer.String(moduleVersion.c_str(), moduleVersion.size());
   writer.EndObject();

   return { buffer.GetString(), buffer.GetSize() };
}

std::string MakeOk(long long id)
{
   Buffer buffer;
   Writer writer(buffer);

   writer.StartObject();
   writer.Key("id");
   writer.Int64(id);
   writer.Key("ok");
   writer.Bool(true);
   writer.EndObject();

   return { buffer.GetString(), buffer.GetSize() };
}

std::string MakeStatusReply(long long id, const Status &status)
{
   Buffer buffer;
   Writer writer(buffer);

   writer.StartObject();
   writer.Key("id");
   writer.Int64(id);
   writer.Key("ok");
   writer.Bool(true);
   WriteStatusFields(writer, status);
   writer.EndObject();

   return { buffer.GetString(), buffer.GetSize() };
}

std::string MakeError(long long id, const std::string &message)
{
   Buffer buffer;
   Writer writer(buffer);

   writer.StartObject();
   writer.Key("id");
   writer.Int64(id);
   writer.Key("ok");
   writer.Bool(false);
   writer.Key("error");
   writer.String(message.c_str(), message.size());
   writer.EndObject();

   return { buffer.GetString(), buffer.GetSize() };
}

std::string MakeTransportEvent(const Status &status)
{
   Buffer buffer;
   Writer writer(buffer);

   writer.StartObject();
   writer.Key("event");
   writer.String("transport");
   WriteStatusFields(writer, status);
   writer.EndObject();

   return { buffer.GetString(), buffer.GetSize() };
}

} // namespace RemoteControl
