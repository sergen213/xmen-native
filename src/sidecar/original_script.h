#pragma once
// Where the scripts of the pictures find things in the program.
#include "image/start.h"
#include "port/port.h"
#include "sidecar/containers.h"

namespace xmn::sidecar::original {
inline constexpr addr kScriptFile = 0x7f3ac8;                                       // a source path of the original: only told to the memory manager
inline constexpr addr kScriptMemory = 0x9b17ac, kScriptManager = 0x9b17b4;
inline constexpr addr kScriptBehaviorTable = 0x7f4ac8, kScriptFactoryTable = 0x7f4498, kAbstractTable = 0x7d0198;
inline const image::Text kScriptFactoryGuid{0x7f44a4, "{4F48D777-E874-4f05-BEB4-F088364B7C5B}"};        // its text
inline const image::Text kScriptChunkName{0x7f4b14, "LuaBehavior"};
inline const image::Text kEventLogFormat{0x7f4afc, "[EID=%d, MID=%d] %s\n"};
inline constexpr addr kDestroyScriptManager = 0x71dad0;     // registered with the runtime


// ---- texts of the program for luaL_argerror and luaL_typerror
inline const image::Text kInvalidElement{0x7f3c84, "invalid element"};
inline const image::Text kInvalidMessage{0x7f3d8c, "invalid message"};
inline const image::Text kInvalidRegistry{0x7f3b54, "invalid registry"};
inline const image::Text kInvalidProperties{0x7f4bac, "invalid properties"};
inline const image::Text kNumberName{0x7fc3c8, "number"};
inline const image::Text kStringName{0x7fd300, "string"};
inline const image::Text kBooleanName{0x7f4050, "boolean"};
inline const image::Text kNumberOrStringName{0x7f4530, "number or string"};

// ---- the functions of each kind of object, in the order in which the program puts them into the table
struct ScriptMethod {
    const char* name;
    addr function;
};
inline constexpr ScriptMethod kElementMethods[] = {
    {"Equals", 0x71a800}, {"Send", 0x71aa00}, {"Post", 0x71aad0}, {"GetRootElement", 0x71ab90}, {"GetParent", 0x71ac20}, {"GetChildByID", 0x71ad50},
    {"GetChildByPosition", 0x71ae30}, {"GetNumChildren", 0x71acb0}, {"GetRegistry", 0x71d3c0}, {"AddChild", 0x71b100}, {"Release", 0x71b1e0}, {"GetID", 0x71a8c0},
    {"GetIndex", 0x71a960}, {"GetString", 0x71cd70}, {"SetTimer", 0x71af10}, {"RemoveTimer", 0x71b020}, {"SetVisible", 0x71b250}, {"SetProperty", 0x71b300},
    {"GetProperty", 0x71b440},
};
inline constexpr ScriptMethod kRegistryMethods[] = {
    {"GetValue", 0x71cb40}, {"SetValue", 0x71bf80}, {"GetNumSubKeys", 0x71a420}, {"GetSubKeyName", 0x71a520}, {"AddKey", 0x71c200}, {"DeleteKey", 0x71a360},
    {"SetWatch", 0x71a620}, {"ClearWatch", 0x71a710},
};
inline constexpr ScriptMethod kRuntimeMethods[] = {
    {"DebugPrint", 0x71b560}, {"CreateMessage", 0x71a030}, {"AsInteger", 0x71b5e0}, {"AsFloat", 0x71b6b0}, {"AsString", 0x71b780}, {"AsWideString", 0x71cf60},
    {"AsElement", 0x71d930}, {"SetInteger", 0x71b860}, {"SetFloat", 0x71b960}, {"SetString", 0x71bb40}, {"SetWideString", 0x71c720}, {"SetElement", 0x71ba50},
    {"SetWideStringBuffer", 0x71db10}, {"SetStringBuffer", 0x71d450},
};
inline constexpr ScriptMethod kPropertyMethods[] = {
    {"AsIntegerProperty", 0x71e510}, {"AsFloatProperty", 0x71e5d0}, {"AsStringProperty", 0x71e660}, {"SetIntegerProperty", 0x71e6f0}, {"SetFloatProperty", 0x71e780},
    {"SetStringProperty", 0x71e810},
};
} // namespace xmn::sidecar::original
