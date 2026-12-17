// Nebula Tide X's license client, from typing a key to running out of time,
// against a pretend server on this computer. Nothing here touches the real
// server or the real license folder.
#include "../../src/License/LicenseClient.h"
#include <iostream>
using namespace amanorsacstudio;

static int failures = 0;
static void check (bool ok, const juce::String& what, const juce::String& detail = {})
{
    std::cout << (ok ? "  PASS  " : "  FAIL  ") << what << (detail.isEmpty() ? juce::String() : "   [" + detail + "]") << std::endl;
    if (! ok) ++failures;
}
static void pump (int ms)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
    MSG m;
    while (juce::Time::getMillisecondCounter() < end)
    {
        while (PeekMessage (&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage (&m); DispatchMessage (&m); }
        Sleep (2);
    }
}

// A signing key made for this run.
struct Signer
{
    BCRYPT_ALG_HANDLE alg {};
    BCRYPT_KEY_HANDLE key {};
    Signer()
    {
        BCryptOpenAlgorithmProvider (&alg, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0);
        BCryptGenerateKeyPair (alg, &key, 256, 0);
        BCryptFinalizeKeyPair (key, 0);
    }
    ~Signer() { BCryptDestroyKey (key); BCryptCloseAlgorithmProvider (alg, 0); }
    void install() const
    {
        struct { BCRYPT_ECCKEY_BLOB h; uint8_t xy[64]; } b {};
        ULONG n = 0;
        BCryptExportKey (key, nullptr, BCRYPT_ECCPUBLIC_BLOB, (PUCHAR) &b, sizeof b, &n, 0);
        kLicenseSigningKey[0] = 0x04;
        std::memcpy (kLicenseSigningKey + 1, b.xy, 64);
    }
    static juce::String url64 (const void* d, size_t n)
    {
        return juce::Base64::toBase64 (d, n).replaceCharacters ("+/", "-_").removeCharacters ("=");
    }
    juce::String sign (const juce::String& body) const
    {
        juce::SHA256 hash (body.toRawUTF8(), body.getNumBytesAsUTF8());
        auto h = hash.getRawData();
        uint8_t sig[64];
        ULONG n = 0;
        BCryptSignHash (key, nullptr, (PUCHAR) h.getData(), 32, sig, 64, &n, 0);
        return url64 (body.toRawUTF8(), body.getNumBytesAsUTF8()) + "." + url64 (sig, 64);
    }
};

// Answers one request at a time with whatever the test has set.
struct Server : juce::Thread
{
    Server() : Thread ("server") { listener.createListener (0, "127.0.0.1"); port = listener.getBoundPort(); startThread(); }
    ~Server() override { signalThreadShouldExit(); listener.close(); stopThread (4000); }
    juce::String url() const { return "http://127.0.0.1:" + juce::String (port); }

    void run() override
    {
        while (! threadShouldExit())
        {
            std::unique_ptr<juce::StreamingSocket> s (listener.waitForNextConnection());
            if (s == nullptr) { wait (5); continue; }
            juce::MemoryOutputStream in;
            char c[2048];
            int need = -1;
            while (s->waitUntilReady (true, 2000) == 1)
            {
                const int n = s->read (c, sizeof c, false);
                if (n <= 0) break;
                in.write (c, (size_t) n);
                const auto t = in.toString();
                const int head = t.indexOf ("\r\n\r\n");
                if (head >= 0 && need < 0) need = head + 4 + t.fromFirstOccurrenceOf ("Content-Length:", false, true).getIntValue();
                if (need >= 0 && (int) in.getDataSize() >= need) break;
            }
            const auto t = in.toString();
            const auto path = t.fromFirstOccurrenceOf (" ", false, false).upToFirstOccurrenceOf (" ", false, false);
            const auto body = juce::JSON::parse (t.fromFirstOccurrenceOf ("\r\n\r\n", false, false));
            std::pair<int, juce::String> a;
            { const juce::ScopedLock sl (lock); seen.add (path + " " + body.getProperty ("licenseKey", "").toString()); a = answer (path, body); }
            const juce::String out = "HTTP/1.1 " + juce::String (a.first) + " X\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "
                                       + juce::String (a.second.getNumBytesAsUTF8()) + "\r\n\r\n" + a.second;
            s->write (out.toRawUTF8(), (int) out.getNumBytesAsUTF8());
        }
    }
    int count (const juce::String& start) { const juce::ScopedLock sl (lock); int n = 0; for (auto& s : seen) n += s.startsWith (start) ? 1 : 0; return n; }
    void set (std::function<std::pair<int, juce::String> (juce::String, juce::var)> f) { const juce::ScopedLock sl (lock); answer = std::move (f); seen.clear(); }

    juce::StreamingSocket listener;
    int port = 0;
    juce::CriticalSection lock;
    juce::StringArray seen;
    std::function<std::pair<int, juce::String> (juce::String, juce::var)> answer;
};

static constexpr juce::int64 hour = 3600000, day = 24 * hour;
static const juce::String key = "NEBU-1A2B-3C4D-5E6F";

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("NebulaXLicenceTest", "");
    folder.createDirectory();
    LicenseClient::testFolder() = folder;
    const auto store = folder.getChildFile ("Amanorsac Studio/Nebula Tide X");
    Signer real, stranger;
    real.install();
    Server server;

    struct Proof { juce::String app = "nebulatidex"; juce::int64 issued = 0, grace = 30 * day, ends = 0; juce::String kind, device, licence; const Signer* by = nullptr; } p;
    auto reply = [&] (const Proof& q)
    {
        return [q, &real] (juce::String path, juce::var body) -> std::pair<int, juce::String>
        {
            if (path.endsWith ("deactivate")) return { 200, "{\"ok\":true}" };
            const auto now = juce::Time::currentTimeMillis() + q.issued;
            auto* o = new juce::DynamicObject();
            juce::var v (o);
            o->setProperty ("deviceKey", q.device.isEmpty() ? body["deviceKey"].toString() : q.device);
            o->setProperty ("licenseKey", q.licence.isEmpty() ? body["licenseKey"].toString() : q.licence);
            if (q.app.isNotEmpty()) o->setProperty ("app", q.app);
            o->setProperty ("issuedAt", now);
            o->setProperty ("expiresAt", now + 2 * day);
            o->setProperty ("graceUntil", now + q.grace);
            if (q.ends != 0) { o->setProperty ("licenseEndsAt", now + q.ends); o->setProperty ("licenseKind", q.kind); }
            return { 200, "{\"proof\":\"" + (q.by != nullptr ? q.by : &real)->sign (juce::JSON::toString (v, true)) + "\"}" };
        };
    };
    auto fails = [] (int status, juce::String body) { return [=] (juce::String, juce::var) { return std::pair<int, juce::String> (status, body); }; };
    auto client = [&] { auto c = std::make_unique<LicenseClient> (server.url()); pump (400); return c; };
    auto enter = [&] (LicenseClient& c, const juce::String& k)
    {
        LicenseResult got;
        bool done = false;
        c.activate (k, [&] (LicenseResult r) { got = r; done = true; });
        for (int i = 0; i < 400 && ! done; ++i) pump (20);
        if (! done) got.message = "no answer";
        return got;
    };
    auto clean = [&] { store.deleteRecursively(); };

    std::cout << "A new computer" << std::endl;
    {
        server.set (reply (p));
        auto c = client();
        check (! c->isLicensed(), "locked until a key is entered");
        check (server.count ("/") == 0, "asks the server nothing before that");
        check (! enter (*c, "  ").ok, "an empty key is refused");
        const auto r = enter (*c, " nebu-1a2b-3c4d-5e6f ");
        check (r.ok && c->isLicensed(), "a key for Nebula Tide X opens it", r.message);
        check (c->daysOfOfflineAccessRemaining() >= 29, "and it works offline for 30 days", juce::String (c->daysOfOfflineAccessRemaining()));
        check (store.getChildFile ("license-key.dat").existsAsFile() && ! folder.getChildFile ("Amanorsac Studio/Nebula Tide").exists(), "kept in Nebula Tide X's own folder");
        check (! store.getChildFile ("license-key.dat").loadFileAsString().contains ("1A2B") && ! store.getChildFile ("license-proof.dat").loadFileAsString().contains ("ey"), "nothing readable in its files");
    }
    std::cout << "Opened again" << std::endl;
    {
        server.set (fails (502, "{\"error\":\"upstream_error\"}"));
        LicenseClient c (server.url());
        check (c.isLicensed(), "open at once, from what is stored");
        pump (300);
        check (server.count ("/") == 0, "without asking, the proof being fresh");
        c.hourPasses(); pump (400);
        check (server.count ("/licenses/activate") == 1 && c.isLicensed(), "a server in trouble never locks it");
    }
    {
        LicenseClient c ("http://127.0.0.1:1");
        c.hourPasses(); pump (3000);
        check (c.isLicensed(), "nor does having no internet");
    }
    {
        const auto file = store.getChildFile ("device.id");
        const auto was = file.loadFileAsString();
        server.set (fails (404, "{\"error\":\"no_such_license\"}"));
        file.replaceWithText (juce::Uuid().toDashedString());
        auto c = client();
        check (! c->isLicensed(), "files copied to another computer don't open it");
        file.replaceWithText (was);
    }

    std::cout << "Keys for something else" << std::endl;
    for (auto app : { "nebulatide", "nebulatide2", "" })
    {
        clean();
        Proof q; q.app = app;
        server.set (reply (q));
        auto c = client();
        const auto r = enter (*c, key);
        pump (300);
        check (! c->isLicensed() && ! r.ok, juce::String (*app != 0 ? app : "no app named") + ": refused", r.message);
        check (server.count ("/licenses/deactivate") == 1, "   and the computer it took is given back");
        check (! store.getChildFile ("license-key.dat").exists() && ! store.getChildFile ("license-proof.dat").exists(), "   nothing is stored");
    }

    std::cout << "Forgeries" << std::endl;
    {
        clean();
        Proof q; q.by = &stranger;
        server.set (reply (q));
        auto c = client();
        check (enter (*c, key).code == "proof_not_verified" && ! c->isLicensed(), "signed by somebody else");
        Proof d; d.device = "another-device-entirely";
        server.set (reply (d));
        check (! enter (*c, key).ok && ! c->isLicensed(), "made for another computer");
        Proof l; l.licence = "NEBU-0000-0000-0000";
        server.set (reply (l));
        check (! enter (*c, key).ok && ! c->isLicensed(), "made for another key");
        server.set (fails (200, "{\"ok\":true,\"licensed\":true}"));
        check (! enter (*c, key).ok && ! c->isLicensed(), "a yes without a proof");
        server.set (fails (200, "{\"proof\":\"" + juce::String::repeatedString ("A", 5000000) + "\"}"));
        check (! enter (*c, key).ok && ! c->isLicensed(), "five megabytes of nonsense");
        server.set (fails (200, "<html>hotel wifi</html>"));
        check (! enter (*c, key).ok && ! c->isLicensed(), "a sign-in page instead of the server");
    }

    std::cout << "Refusals, in words" << std::endl;
    {
        clean();
        auto c = client();
        server.set (fails (404, "{\"error\":\"no_such_license\"}"));
        check (enter (*c, key).message.contains ("recognised"), "a wrong key");
        server.set (fails (409, "{\"error\":\"device_limit_reached\",\"max_devices\":2,\"devices\":[{\"device_name\":\"CHURCH-PC\"},{\"device_name\":\"Laptop\"}]}"));
        const auto r = enter (*c, key);
        check (r.message.contains ("CHURCH-PC and Laptop"), "two computers already", r.message);
        server.set (fails (409, "{\"error\":\"device_limit_reached\",\"devices\":\"?\"}"));
        check (enter (*c, key).message.contains ("as many computers"), "the same, without their names");
        server.set (fails (418, "{\"error\":\"something_new\"}"));
        check (! enter (*c, key).ok && ! c->isLicensed(), "an answer nobody has heard of");
        check (! store.getChildFile ("license-key.dat").exists(), "none of them stores the key");
    }

    std::cout << "Trials and time" << std::endl;
    {
        clean();
        Proof q; q.ends = q.grace = 5 * day - hour; q.kind = "trial";
        server.set (reply (q));
        auto c = client();
        enter (*c, key);
        check (c->isLicensed() && c->getLicenseKind() == "trial" && c->daysUntilEnd() == 5, "a trial knows its last day", juce::String (c->daysUntilEnd()));
        server.set (fails (403, "{\"error\":\"license_expired\",\"trial\":true,\"message\":\"Your 7-day trial of Nebula Tide X ended. Buy it to keep using it.\"}"));
        c->hourPasses(); pump (400);
        check (! c->isLicensed() && c->getNotice().contains ("trial"), "an ended trial locks, and says why", c->getNotice());
        check (! store.getChildFile ("license-proof.dat").exists(), "its proof is gone");
        c->hourPasses(); c->hourPasses(); pump (400);
        check (server.count ("/") == 1, "and it stops asking");
        server.set (reply (Proof()));
        c.reset();
        c = client();
        check (c->isLicensed() && c->getLicenseEndsAt() == 0, "bought with the same key, it opens by itself next time");
        server.set (reply (p));
        c->hourPasses(); pump (400);
        check (c->isLicensed(), "still open an hour later");
    }
    {
        clean();
        Proof q; q.issued = -31 * day;
        server.set (reply (q));
        auto c = client();
        enter (*c, key);
        check (! c->isLicensed(), "31 days without the server locks it");
        Proof f; f.issued = 20 * day;
        server.set (reply (f));
        enter (*c, key);
        check (! c->isLicensed(), "so does turning the clock back");
        Proof o; o.issued = -20 * day;
        server.set (reply (o));
        enter (*c, key);
        check (c->isLicensed(), "20 days is fine");
        c.reset();
        server.set (reply (p));
        c = client();
        check (server.count ("/licenses/activate") == 1 && c->daysOfOfflineAccessRemaining() >= 29, "and an old proof is renewed on opening");
    }

    std::cout << "Moving to another computer" << std::endl;
    {
        server.set (fails (502, "{\"error\":\"upstream_error\"}"));
        auto c = client();
        bool ok = true;
        c->deactivateThisDevice ([&] (LicenseResult r) { ok = r.ok; }); pump (500);
        check (! ok && c->isLicensed(), "a deactivation that failed changes nothing");
        server.set (reply (p));
        c->deactivateThisDevice ([&] (LicenseResult r) { ok = r.ok; }); pump (500);
        check (ok && ! c->isLicensed() && ! store.getChildFile ("license-key.dat").exists(), "one that worked locks it and forgets the key");
    }
    folder.deleteRecursively();
    std::cout << (failures == 0 ? "ALL PASSED" : juce::String (failures) + " FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}
