// launch.exe PROBE.DLL PROGRAM.EXE [arguments]: starts the program with the probe loaded before its first instruction.
#include <windows.h>
#include <cstdio>
#include <string>

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    std::string command = std::string("\"") + argv[2] + "\"";
    for (int i = 3; i < argc; ++i) command += std::string(" ") + argv[i];
    STARTUPINFOA start{};
    start.cb = sizeof start;
    PROCESS_INFORMATION process{};
    if (!CreateProcessA(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_SUSPENDED, nullptr, nullptr, &start, &process)) {
        fprintf(stderr, "launch: cannot start %s: %lu\n", argv[2], GetLastError());
        return 1;
    }
    std::string probe = argv[1];
    void* remote = VirtualAllocEx(process.hProcess, nullptr, probe.size() + 1, MEM_COMMIT, PAGE_READWRITE);
    WriteProcessMemory(process.hProcess, remote, probe.c_str(), probe.size() + 1, nullptr);
    auto load = reinterpret_cast<LPTHREAD_START_ROUTINE>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleA("kernel32.dll"), "LoadLibraryA")));
    HANDLE thread = CreateRemoteThread(process.hProcess, nullptr, 0, load, remote, 0, nullptr);
    DWORD module = 0;
    WaitForSingleObject(thread, INFINITE);
    GetExitCodeThread(thread, &module);
    if (!module) {
        fprintf(stderr, "launch: the probe was not loaded\n");
        TerminateProcess(process.hProcess, 1);
        return 1;
    }
    ResumeThread(process.hThread);
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(process.hProcess, &code);
    return int(code);
}
