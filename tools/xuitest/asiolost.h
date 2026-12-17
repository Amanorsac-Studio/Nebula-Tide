// NebulaXUiTest <folder> --asio-lost: an ASIO driver that asks to be restarted
// and cannot be loaded again (unplugged, or taken by another program).
// The driver lives in this process; the registry it is listed in is a temporary
// one that only this process sees.
#pragma once
#include "../../src/x/XAudio.h"
#if JUCE_ASIO
#include <iasiodrv.h>
#include <dbghelp.h>
#pragma comment (lib, "dbghelp.lib")

static const CLSID fakeId { 0x6e3a51c2, 0x2b7d, 0x4b1e, { 0x9d, 0x31, 0x5a, 0x10, 0x77, 0xe2, 0x4c, 0x01 } };
struct FakeAsio : public IASIO, public juce::Thread
{
    FakeAsio() : juce::Thread ("fake asio") {}
    ~FakeAsio() { stopThread (2000); }
    inline static ASIOCallbacks* call = nullptr;
    inline static std::atomic<int> blocks { 0 };
    std::atomic<ULONG> refs { 1 };
    std::vector<std::vector<int>> memory;
    long size = 512;
    HRESULT STDMETHODCALLTYPE QueryInterface (REFIID id, void** o) override
    {
        *o = nullptr;
        if (id != fakeId && id != __uuidof (IUnknown)) return E_NOINTERFACE;      // Windows asks for others, and would use them
        *o = static_cast<IASIO*> (this); AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { const auto r = --refs; if (r == 0) delete this; return r; }
    ASIOBool init (void*) override { return ASIOTrue; }
    void getDriverName (char* n) override { strcpy (n, "Fake"); }
    long getDriverVersion() override { return 1; }
    void getErrorMessage (char* s) override { *s = 0; }
    ASIOError start() override { if (! memory.empty()) startThread(); return ASE_OK; }
    ASIOError stop() override { stopThread (2000); return ASE_OK; }
    ASIOError getChannels (long* i, long* o) override { *i = 0; *o = 2; return ASE_OK; }
    ASIOError getLatencies (long* i, long* o) override { *i = *o = size; return ASE_OK; }
    ASIOError getBufferSize (long* a, long* b, long* p, long* g) override { *a = *b = *p = 512; *g = 0; return ASE_OK; }
    ASIOError canSampleRate (ASIOSampleRate r) override { return std::abs ((double) r - 48000.0) < 1 ? ASE_OK : ASE_NoClock; }
    ASIOError getSampleRate (ASIOSampleRate* r) override { *r = 48000.0; return ASE_OK; }
    ASIOError setSampleRate (ASIOSampleRate) override { return ASE_OK; }
    ASIOError getClockSources (ASIOClockSource*, long* n) override { *n = 0; return ASE_OK; }
    ASIOError setClockSource (long) override { return ASE_OK; }
    ASIOError getSamplePosition (ASIOSamples*, ASIOTimeStamp*) override { return ASE_SPNotAdvancing; }
    ASIOError getChannelInfo (ASIOChannelInfo* i) override { i->type = ASIOSTInt32LSB; i->isActive = 1; i->channelGroup = 0; strcpy (i->name, "Out"); return ASE_OK; }
    ASIOError createBuffers (ASIOBufferInfo* b, long n, long s, ASIOCallbacks* c) override
    {
        memory.assign ((size_t) n * 2, std::vector<int> ((size_t) s)); size = s; call = c;
        for (long i = 0; i < n; ++i) for (int k = 0; k < 2; ++k) b[i].buffers[k] = memory[(size_t) (i * 2 + k)].data();
        return ASE_OK;
    }
    ASIOError disposeBuffers() override { stopThread (2000); memory.clear(); return ASE_OK; }
    ASIOError controlPanel() override { return ASE_OK; }
    ASIOError future (long, void*) override { return ASE_InvalidParameter; }
    ASIOError outputReady() override { return ASE_NotPresent; }
    void run() override { for (long i = 0; ! threadShouldExit(); i ^= 1) { call->bufferSwitch (i, ASIOTrue); ++blocks; wait (10); } }
};
struct FakeFactory : public IClassFactory
{
    HRESULT STDMETHODCALLTYPE QueryInterface (REFIID id, void** o) override
    {
        *o = nullptr;
        if (id != __uuidof (IClassFactory) && id != __uuidof (IUnknown)) return E_NOINTERFACE;
        *o = this; return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 2; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE CreateInstance (IUnknown*, REFIID, void** o) override { *o = static_cast<IASIO*> (new FakeAsio()); return S_OK; }
    HRESULT STDMETHODCALLTYPE LockServer (BOOL) override { return S_OK; }
};

// The functions on the way to a crash. Names need a build linked with /DEBUG.
static void whereItCrashed (void* info)
{
    auto c = *static_cast<EXCEPTION_POINTERS*> (info)->ContextRecord;
    const auto me = GetCurrentProcess();
    SymInitialize (me, nullptr, TRUE);
    STACKFRAME64 f {};
    f.AddrPC.Offset = c.Rip; f.AddrStack.Offset = c.Rsp; f.AddrFrame.Offset = c.Rbp;
    f.AddrPC.Mode = f.AddrStack.Mode = f.AddrFrame.Mode = AddrModeFlat;
    std::cout << "CRASHED" << std::endl;
    for (int i = 0; i < 25 && StackWalk64 (IMAGE_FILE_MACHINE_AMD64, me, GetCurrentThread(), &f, &c, nullptr, SymFunctionTableAccess64, SymGetModuleBase64, nullptr); ++i)
    {
        alignas (SYMBOL_INFO) char space[sizeof (SYMBOL_INFO) + 300] {};
        auto* s = reinterpret_cast<SYMBOL_INFO*> (space); s->SizeOfStruct = sizeof (SYMBOL_INFO); s->MaxNameLen = 299;
        DWORD64 off = 0;
        std::cout << "  " << (SymFromAddr (me, f.AddrPC.Offset, &off, s) ? s->Name : "?") << " + " << std::hex << off << "   rva " << (f.AddrPC.Offset - SymGetModuleBase64 (me, f.AddrPC.Offset)) << std::dec << std::endl;
    }
    std::_Exit (99);
}

static int asioLostTest()
{
    juce::SystemStats::setApplicationCrashHandler (whereItCrashed);
    (void) CoInitialize (nullptr);
    static FakeFactory factory;
    DWORD cookie = 0;
    auto plug = [&] { return CoRegisterClassObject (fakeId, &factory, CLSCTX_INPROC_SERVER, REGCLS_MULTIPLEUSE, &cookie) == S_OK; };
    check (plug(), "the pretend driver is there");

    const wchar_t* root = L"Software\\NebulaXUiTest";
    const juce::String id ("{6E3A51C2-2B7D-4B1E-9D31-5A1077E24C01}");
    HKEY list = 0, classes = 0, k = 0;
    RegCreateKeyExW (HKEY_CURRENT_USER, (juce::String (root) + "\\list").toWideCharPointer(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &list, nullptr);
    RegCreateKeyExW (HKEY_CURRENT_USER, (juce::String (root) + "\\classes").toWideCharPointer(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &classes, nullptr);
    auto text = [&k] (const wchar_t* name, const juce::String& v) { RegSetValueExW (k, name, 0, REG_SZ, (const BYTE*) v.toWideCharPointer(), (DWORD) (v.length() + 1) * 2); RegCloseKey (k); };
    for (auto* name : { L"clsid", L"description" })
    { RegCreateKeyExW (list, L"software\\asio\\Pretend ASIO", 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &k, nullptr); text (name, juce::String (name) == "clsid" ? id : juce::String ("Pretend ASIO")); }
    RegCreateKeyExW (classes, ("clsid\\" + id + "\\InprocServer32").toWideCharPointer(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &k, nullptr); text (nullptr, "pretend.dll");

    juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Standalone);
    auto own = std::make_unique<P>();
    juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined);
    {
        juce::AudioDeviceManager dm;
        juce::AudioProcessorPlayer player;
        player.setProcessor (own.get());
        dm.getAvailableDeviceTypes();
        RegOverridePredefKey (HKEY_LOCAL_MACHINE, list); RegOverridePredefKey (HKEY_CLASSES_ROOT, classes);
        for (auto* t : dm.getAvailableDeviceTypes()) if (t->getTypeName() == "ASIO") t->scanForDevices();
        RegOverridePredefKey (HKEY_LOCAL_MACHINE, nullptr); RegOverridePredefKey (HKEY_CLASSES_ROOT, nullptr);
        dm.setCurrentAudioDeviceType ("ASIO", true);
        juce::AudioDeviceManager::AudioDeviceSetup s;
        s.outputDeviceName = s.inputDeviceName = "Pretend ASIO"; s.sampleRate = 48000; s.bufferSize = 512;
        const auto error = dm.setAudioDeviceSetup (s, true);
        dm.addAudioCallback (&player);
        auto open = [&dm] (const char* name) { auto* d = dm.getCurrentAudioDevice(); return d != nullptr && d->isOpen() && (name == nullptr || d->getName() == name); };
        pump (300);
        check (open ("Pretend ASIO") && FakeAsio::blocks > 5, "it opens and plays", error);
        ntxui::AudioGuard guard;
        check (guard.check (dm).isEmpty(), "and all is well");

        std::cout << "It restarts" << std::endl;
        FakeAsio::call->asioMessage (kAsioResetRequest, 0, nullptr, nullptr); pump (1500);
        const int before = FakeAsio::blocks; pump (300);
        check (open ("Pretend ASIO") && FakeAsio::blocks > before, "and plays on");

        std::cout << "It restarts, and is gone for a moment" << std::endl;
        FakeAsio::call->asioMessage (kAsioResetRequest, 0, nullptr, nullptr);
        CoRevokeClassObject (cookie);
        pump (1500);
        check (! open ("Pretend ASIO"), "the app is still here, and knows the sound has stopped");
        juce::String said = guard.check (dm); pump (200);
        check (plug(), "it comes back");
        for (int i = 0; i < 3; ++i) { const auto m = guard.check (dm); if (m.isNotEmpty()) said = m; pump (500); }
        const int b2 = FakeAsio::blocks; pump (300);
        check (open ("Pretend ASIO") && FakeAsio::blocks > b2, "and so does the sound, by itself", said);

        std::cout << "It restarts, and is gone for good" << std::endl;
        FakeAsio::call->asioMessage (kAsioResetRequest, 0, nullptr, nullptr);
        CoRevokeClassObject (cookie);
        pump (1500);
        said = {};
        for (int i = 0; i < 12; ++i) { const auto m = guard.check (dm); if (m.isNotEmpty()) said = m; pump (300); }
        check (open (nullptr) && ! open ("Pretend ASIO"), "the Windows output takes over", dm.getCurrentAudioDevice() != nullptr ? dm.getCurrentAudioDevice()->getName() : juce::String ("none"));
        check (said.contains ("Pretend ASIO"), "and the person is told", said);
        dm.removeAudioCallback (&player); dm.closeAudioDevice(); player.setProcessor (nullptr);
    }
    own.reset();
    RegCloseKey (list); RegCloseKey (classes); RegDeleteTreeW (HKEY_CURRENT_USER, root);
    std::cout << (failures == 0 ? "ALL PASSED" : "FAILED") << std::endl;
    return failures;
}
#else
static int asioLostTest() { std::cout << "ASIO is off in this build" << std::endl; return 0; }
#endif
