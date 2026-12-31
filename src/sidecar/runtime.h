#pragma once
// "CSidecarRuntime": the one object of the library that knows its pictures (user interfaces), the factories of behaviors, who loads the
// parts of each kind of resource, and what is ticked. The program makes it with its allocator and ends it.
#include "sidecar/package.h"

namespace xmn::sidecar {
struct Element;
struct ElementEvent;
struct UserInterface;

// Tells a set of listeners of the time that passed (the runtime). The listeners' interface has one function: Tick(ticker, seconds, share).
struct Ticker {
    static constexpr addr kListenersTable = 0x7f617c, kInterfaceTable = 0x7f719c;
    addr table;
    Set<addr> listeners;
    addr current;                                           // the listener that is being told
    String name;                                            // of the profiler's timer

    void destruct();
    void set_name(const char* to);
    int32_t add_listener(addr listener);                    // 0 if it is one already
    int32_t remove_listener(addr listener);                 // 0 if it is none
    // share: `budget` divided among the listeners.
    void tick(float seconds, float budget);
};
static_assert(sizeof(Ticker) == 0x18);

// Loads the packages of the scheme "file": the program's storage behind a path. Its functions are still the program's, but for the end.
struct FileLoader {
    static constexpr addr kTable = 0x7f618c, kDeadTable = 0x7d0944;
    addr table;
    void release_self();
};

struct Runtime {
    enum Function : uint32_t { AddListener = 0, RemoveListener = 1, Tick = 2, CreateUi = 3, TellPictures = 4, AddFactory = 5, AddLoader = 6, RemoveLoader = 7 };
    static constexpr addr kTable = 0x7f61b0, kFactoriesTable = 0x7f616c, kLoadersTable = 0x7f6170, kPicturesTable = 0x7f6174, kLoaderSetTable = 0x7f6178;
    Ticker ticker;
    Map<Guid, addr> factories;                              // BehaviorFactory*
    Map<uint16_t, Set<addr>> loaders;                       // by the kind of resource: who hears of each that comes and goes
    Set<addr> pictures;                                     // UserInterface*
    Ptr<FileLoader> file_loader;

    Runtime* construct();
    void destruct();
    // Makes a picture from a resource of a package; `parent`: the picture whose root it hangs below. 0 if it cannot.
    UserInterface* create_ui(addr context, Resource* from, UserInterface* parent);
    int32_t remove_ui(UserInterface*);
    UserInterface* ui_at(uint32_t index) const;             // of the ticked pictures, 0 past the last
    int32_t tell_pictures(ElementEvent*);                   // the roots of the ticked ones; 0 if one refuses
    addr factory_of(const Guid*) const;                     // 0 if there is none
    int32_t add_factory(const Guid*, addr factory);         // 0 if the kind has one
    int32_t add_loader(uint16_t kind, addr loader);
    int32_t remove_loader(uint16_t kind, addr loader);      // 0 if it is none
    int32_t add_resource(Resource*);                        // 0 if a loader of its kind refuses it
    int32_t remove_resource(Resource*);
};
static_assert(sizeof(Runtime) == 0x34 && offsetof(Runtime, factories) == 0x18 && offsetof(Runtime, loaders) == 0x20 && offsetof(Runtime, pictures) == 0x28);
inline Ptr<Runtime>& runtime_instance() { return guest::ref<Ptr<Runtime>>(0x9b17bc); }
inline Runtime* runtime() { return runtime_instance().get(); } // the program makes it before anything asks

// The loaders of a kind of resource, made if there are none.
Set<addr>* loaders_of(Map<uint16_t, Set<addr>>*, const uint16_t* kind);
void destroy_loaders(Map<uint16_t, Set<addr>>*, Map<uint16_t, Set<addr>>::Node*);

// "IMemoryManager": the object behind memory() in containers.h; it only hands out the program's allocator.
struct MemoryService {
    static constexpr addr kTable = 0x7f5f20, kInterfaceTable = 0x7f5f18;
    addr table;
    Ptr<MemoryManager> allocator;
    MemoryService* construct(MemoryManager*);
    void destruct();
};
inline Ptr<MemoryService>& memory_service_instance() { return guest::ref<Ptr<MemoryService>>(0x9b17b8); }

// The start and the end of the whole library. Without an allocator it takes the default one of the C library.
int32_t create_runtime(MemoryManager* allocator);
void destroy_runtime();

// The default allocator of the program (a static object); its functions are the program's.
struct DefaultAllocator {
    static constexpr addr kTable = 0x7f615c, kInterfaceTable = 0x7d08b0;
    addr table;
    DefaultAllocator* construct() { return table = kTable, this; }
    void destruct() { table = kInterfaceTable; }
};
} // namespace xmn::sidecar
