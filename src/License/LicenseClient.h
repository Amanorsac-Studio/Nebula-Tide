// ============================================================================
//  LicenseClient.h -- Nebula Tide's client for the Amanorsac licensing service.
//  Copied from SecondOut's LicenseClient.h (the studio's reference
//  implementation, see Amanorsac Studio/Security/license-integration-for-
//  developers.md section 6) with only the constants in that section changed.
//  No accounts, no sessions, no downloads -- a plugin purchase should not
//  require creating an account. The license key itself is the whole credential.
//
//  Three decisions carried over from StoreClient.h, for the same reasons:
//
//  1. EVERY NETWORK CALL IS ASYNCHRONOUS, off the message thread. This runs
//     inside a DAW; a synchronous HTTP call from the message thread is a UI
//     freeze waiting for bad wifi.
//
//  2. THE PLUGIN STAYS USABLE OFFLINE. A signed activation proof, cached
//     locally and verified against the key compiled into the binary, is what
//     says "this device is licensed" with no connection. A studio with no
//     internet must still be able to open a session using this plugin.
//
//  3. FAILURE IS ALWAYS A MESSAGE, NEVER A CRASH OR A LIE. Callbacks carry a
//     WeakReference so one that outlives this object is dropped silently.
// ============================================================================
#pragma once

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include "LicenseCrypto.h"

#include <atomic>
#include <cmath>
#include <functional>
#include <vector>

namespace amanorsacstudio
{

//==============================================================================
struct LicenseResult
{
    bool ok { false };
    int  httpStatus { 0 };
    juce::String code;        // machine-readable, e.g. "device_limit_reached"
    juce::String message;     // always safe to show the user
    juce::var    body;

    static LicenseResult success (juce::var b = {}) { LicenseResult r; r.ok = true; r.body = std::move (b); return r; }
    static LicenseResult failure (juce::String m, juce::String c = {}, int status = 0)
    {
        LicenseResult r; r.message = std::move (m); r.code = std::move (c); r.httpStatus = status; return r;
    }
};

struct LicenseDevice
{
    juce::String label;
    juce::int64  activatedAt { 0 };
    juce::int64  lastSeenAt { 0 };
};

//==============================================================================
class LicenseClient : private juce::Timer
{
public:
    explicit LicenseClient (juce::String baseUrlIn = {})
        : pool (1)
    {
        baseUrl = normaliseBaseUrl (baseUrlIn.isNotEmpty() ? baseUrlIn : defaultBaseUrl());
        loadDeviceKey();
        loadCachedProof();

        // A stored key with no usable proof is what a failed activation leaves
        // behind, and what an expired grace window decays to. Re-run the
        // activation heartbeat now rather than making someone sit in front of
        // the activation screen until the hourly timer comes round; it costs
        // no device seat (see activate()). X also renews a proof that is getting
        // old: an app opened for an hour at a time never reaches the timer.
        const bool stale = product::named && juce::Time::currentTimeMillis() - proofIssuedAt > 12LL * 60 * 60 * 1000;
        if (licenseKey.isNotEmpty() && (! isLicensed() || stale))
            activate (licenseKey, {});

        // Re-validate periodically so a long-running DAW session's offline
        // window keeps rolling forward rather than counting down to zero.
        startTimer (60 * 60 * 1000);
    }

    ~LicenseClient() override
    {
        stopTimer();
        pool.removeAllJobs (true, 4000);
        masterReference.clear();
    }

    /**
     * The live licensing service. The environment override exists for
     * development only - the DEFAULT must stay the real server, because a
     * dev fallback here means every genuine activation goes to a machine
     * that isn't there (see the studio's licensing notes, section 7).
     */
    static juce::String defaultBaseUrl()
    {
       #if NEBULA_X && ! JUCE_DEBUG
        return "https://amanorsac.studio";           // a shipped copy talks to nobody else
       #else
        auto fromEnv = juce::SystemStats::getEnvironmentVariable ("AMANORSAC_LICENSE_URL", {});
        return fromEnv.isNotEmpty() ? fromEnv : "https://amanorsac.studio";
       #endif
    }

    juce::String getBaseUrl() const { return baseUrl; }

    //==========================================================================
    //  activation
    //==========================================================================

    using ResultCallback = std::function<void (LicenseResult)>;

    /**
     * Activates (or re-validates) this device against a license key. Safe to
     * call repeatedly -- re-activating an already-active device refreshes the
     * cached proof instead of consuming a second seat.
     */
    void activate (const juce::String& licenseKeyIn, ResultCallback done)
    {
        const auto key = licenseKeyIn.trim().toUpperCase();
        if (key.isEmpty())
        {
            if (done) done (LicenseResult::failure ("Enter a license key.", "license_key_required"));
            return;
        }

        auto* obj = new juce::DynamicObject();
        obj->setProperty ("licenseKey", key);
        obj->setProperty ("deviceKey", deviceKey);
        obj->setProperty ("deviceLabel", juce::SystemStats::getComputerName());

        request ("POST", "/licenses/activate", juce::var (obj),
                 [safe = makeSafe(), key, cb = std::move (done)] (LicenseResult r)
        {
            auto* self = safe.get();
            if (self == nullptr)
                return;

            if (r.ok)
            {
                // adoptProof() checks the proof's licenseKey against this one,
                // so it has to be set first - and put back if the proof turns
                // out not to verify, so a rejected activation leaves nothing
                // half-applied on disk.
                const auto previousKey = self->licenseKey;
                self->licenseKey = key;

                const auto proof = r.body.getProperty ("proof", "").toString();
                self->refusal = Refusal::none;
                if (proof.isNotEmpty() && self->adoptProof (proof))
                {
                    self->persistLicenseKey();
                    self->ended = false;
                    self->notice.clear();
                }
                else if (self->refusal == Refusal::otherProduct)
                {
                    // A real key, for something else. Asking took one of its
                    // computers, so hand that back, unless this key is the one
                    // keeping the app open.
                    self->licenseKey = previousKey;
                    if (! (self->isLicensed() && previousKey == key)) self->release (key);
                    r = LicenseResult::failure (juce::String ("That key is for a different Amanorsac app. ") + product::name
                                                  + " has its own key, listed under My Apps.", "other_product", r.httpStatus);
                }
                else if (self->refusal == Refusal::productNotNamed)
                {
                    self->licenseKey = previousKey;
                    if (! (self->isLicensed() && previousKey == key)) self->release (key);
                    r = LicenseResult::failure (juce::String ("The license server didn't say which app that key is for, so ") + product::name
                                                  + " can't accept it yet. Contact support at amanorsac.studio.", "product_not_named", r.httpStatus);
                }
                else
                {
                    self->licenseKey = previousKey;

                    // A 200 carrying a proof this build cannot verify means the
                    // key compiled in isn't the one the server signs with.
                    // Say what is actually wrong instead of reporting success
                    // and leaving someone locked out with no explanation.
                    r = LicenseResult::failure (juce::String ("This license couldn't be verified by this version of ")
                                                + juce::String (product::name) + ". Please install the latest version and try again.",
                                                "proof_not_verified", r.httpStatus);
                }
            }
            else if (r.code == "device_limit_reached")
            {
                r.message = "This license is already active on the maximum number of devices. "
                            "Deactivate one from within the plugin on that machine, or contact support.";
                if (product::named) r.message = whereItIsActive (r.body);
            }
            else if (product::named && key == self->licenseKey && (r.code == "license_expired" || r.code == "trial_used_on_device"))
            {
                // It has ended. The proof goes and the hourly asking stops; the
                // key stays, because buying the app after a trial keeps it.
                self->dropProof();
                self->ended = true;
                self->notice = r.message;
            }

            if (cb) cb (r);
        });
    }

    /** Frees this device's seat so it can be re-activated elsewhere. */
    void deactivateThisDevice (ResultCallback done)
    {
        if (licenseKey.isEmpty())
        {
            if (done) done (LicenseResult::failure ("No license is active on this device.", "no_license"));
            return;
        }

        auto* obj = new juce::DynamicObject();
        obj->setProperty ("licenseKey", licenseKey);
        obj->setProperty ("deviceKey", deviceKey);

        request ("POST", "/licenses/deactivate", juce::var (obj),
                 [safe = makeSafe(), cb = std::move (done)] (LicenseResult r)
        {
            if (auto* self = safe.get())
                if (r.ok)
                    self->clearLicense();
            if (cb) cb (r);
        });
    }

    void forgetLicenseOnThisDeviceOnly()
    {
        clearLicense();
    }

    //==========================================================================
    //  status -- answers "is this device licensed?" with no network at all
    //==========================================================================

    juce::String getLicenseKey() const noexcept { return licenseKey; }

    /**
     * Is this device licensed RIGHT NOW, as far as we can tell -- including
     * with no network. The cached proof is a server-signed statement
     * verified against the key compiled into this binary and bound to this
     * device, so it cannot be forged by editing a file or copying it from
     * another machine.
     *
     * REAL-TIME SAFE: this is the gate render() calls on the audio thread
     * (Nebula Tide keeps the pads silent until licensed; see
     * PluginProcessor.cpp), so it must never touch the non-atomic fields
     * below directly - those are written from the message thread inside
     * activate()'s callback. licensedFlag is the single atomic word
     * published for this; recomputeLicensedFlag() is what keeps it current.
     */
    bool isLicensed() const noexcept { return licensedFlag.load (std::memory_order_relaxed); }

    /** Days until the offline proof stops working. Negative if it already has. */
    int daysOfOfflineAccessRemaining() const
    {
        if (! proofValid)
            return 0;
        const auto now = juce::Time::getCurrentTime().toMilliseconds();
        return (int) ((proofGraceUntil - now) / (24LL * 60LL * 60LL * 1000LL));
    }

    /** A trial or a beta: when it ends (0 = it doesn't), and which it is. */
    juce::int64 getLicenseEndsAt() const noexcept { return proofValid ? endsAt : 0; }
    juce::String getLicenseKind() const { return proofValid ? kind : juce::String(); }
    int daysUntilEnd() const { return (int) std::ceil ((double) (getLicenseEndsAt() - juce::Time::currentTimeMillis()) / 86400000.0); }

    /** Why a licence that was working has stopped, in words for the customer. */
    juce::String getNotice() const { return notice; }

    bool isOfflineProofExpiring() const
    {
        if (! proofValid)
            return false;
        const auto now = juce::Time::getCurrentTime().toMilliseconds();
        return now > proofExpiresAt && now <= proofGraceUntil;
    }

    //==========================================================================
private:
    //==========================================================================

    juce::WeakReference<LicenseClient> makeSafe() { return this; }

    static juce::String normaliseBaseUrl (juce::String url)
    {
        while (url.endsWithChar ('/'))
            url = url.dropLastCharacters (1);
        return url;
    }

    void request (juce::String method, juce::String path, juce::var jsonBody, ResultCallback done)
    {
        const auto url = baseUrl + path;

        pool.addJob ([method, url, jsonBody, cb = std::move (done)]() mutable
        {
            auto result = performRequest (method, url, jsonBody);
            juce::MessageManager::callAsync ([result, cb = std::move (cb)]() mutable
            {
                if (cb) cb (result);
            });
        });
    }

    static LicenseResult performRequest (const juce::String& method, const juce::String& url,
                                         const juce::var& jsonBody)
    {
        juce::URL u (url);
        const bool hasBody = ! jsonBody.isVoid();
        if (hasBody)
            u = u.withPOSTData (juce::JSON::toString (jsonBody, true));

        juce::String headers;
        headers << "Accept: application/json\r\n";
        if (hasBody)
            headers << "Content-Type: application/json\r\n";

        int status = 0;
        auto options = juce::URL::InputStreamOptions (hasBody ? juce::URL::ParameterHandling::inPostData
                                                              : juce::URL::ParameterHandling::inAddress)
                           .withExtraHeaders (headers)
                           .withConnectionTimeoutMs (15000)
                           .withStatusCode (&status)
                           .withHttpRequestCmd (method);

        std::unique_ptr<juce::InputStream> stream (u.createInputStream (options));
        if (stream == nullptr)
            return LicenseResult::failure ("Couldn't reach the license server. Check your connection.",
                                           "network_error", 0);

        // An answer is a few hundred bytes. Whatever sends more than this is not the licence server.
        juce::MemoryBlock reply;
        stream->readIntoMemoryBlock (reply, 64 * 1024);
        const auto text = reply.toString();
        const auto parsed = juce::JSON::parse (text);

        LicenseResult r;
        r.httpStatus = status;
        r.body = parsed;

        if (status >= 200 && status < 300)
        {
            r.ok = true;
            return r;
        }

        r.ok = false;
        r.code = parsed.getProperty ("error", "").toString();
        r.message = parsed.getProperty ("message", "").toString();
        if (r.message.isEmpty())
            r.message = friendlyMessageFor (status, r.code);
        return r;
    }

    static juce::String friendlyMessageFor (int status, const juce::String& code)
    {
        if (code == "no_such_license")      return "That license key wasn't recognised. Check for typos.";
        if (code == "license_revoked")      return "This license is no longer valid. Contact support.";
        if (code == "device_limit_reached") return "This license is already active on too many devices.";
        if (status == 429)                  return "Too many attempts. Please wait a moment.";
        if (status >= 500)                  return "The license server is having trouble. Please try again shortly.";
        return "Something went wrong (" + juce::String (status) + ").";
    }

    void timerCallback() override
    {
        recomputeLicensedFlag();   // catches the boundary even with no network at all
        if (licenseKey.isNotEmpty() && ! ended)
            activate (licenseKey, {});   // silent re-validation; refreshes the cached proof
    }

    /**
     * Message-thread-only: recomputes the real-time-safe licensedFlag from
     * the current proof state and wall-clock time. Called whenever the proof
     * changes and once an hour regardless, so the flag correctly flips false
     * once graceUntil passes even if the plugin never talks to the server
     * again (no crash, no dialog on the audio thread - correction just stops
     * being applied, same as any other "can't do it right now" state).
     */
    void recomputeLicensedFlag()
    {
        bool licensed = false;
        if (proofValid && licenseKey.isNotEmpty())
        {
            const auto now = juce::Time::getCurrentTime().toMilliseconds();
            // Clock rolled back behind the proof's own issue time: refuse
            // rather than hand out an indefinite offline license.
            const bool clockRolledBack = now + (48LL * 60LL * 60LL * 1000LL) < proofIssuedAt;
            licensed = ! clockRolledBack && now <= proofGraceUntil;
        }
        licensedFlag.store (licensed, std::memory_order_relaxed);
    }

    //==========================================================================
    //  persistence
    //==========================================================================

   #if AMANORSAC_LICENSE_TEST
public:
    static juce::File& testFolder() { static juce::File f; return f; }
    void hourPasses() { timerCallback(); }
private:
   #endif
    static juce::File appDataDir()
    {
       #if JUCE_WINDOWS
        auto base = juce::File::getSpecialLocation (juce::File::windowsLocalAppData);
       #elif JUCE_MAC
        // userApplicationDataDirectory is ~/Library on macOS; app state belongs
        // one level down, in Application Support.
        auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                        .getChildFile ("Application Support");
       #else
        auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
       #endif
       #if AMANORSAC_LICENSE_TEST
        base = testFolder();
       #endif
        auto dir = base.getChildFile ("Amanorsac Studio").getChildFile (product::name);
        dir.createDirectory();
        return dir;
    }

    static juce::File proofFile()  { return appDataDir().getChildFile ("license-proof.dat"); }
    static juce::File deviceFile() { return appDataDir().getChildFile ("device.id"); }
    static juce::File keyFile()    { return appDataDir().getChildFile ("license-key.dat"); }

    /**
     * A random id generated once, stored locally. Deliberately NOT a hardware
     * serial or MAC address -- it's personal data under GDPR, it breaks when
     * a drive is upgraded, and a determined sharer defeats either kind of id
     * anyway. This limits casual sharing, which is the honest goal.
     */
    void loadDeviceKey()
    {
        auto f = deviceFile();
        if (f.existsAsFile())
        {
            deviceKey = f.loadFileAsString().trim();
            if (deviceKey.length() >= 16 && deviceKey.length() <= 128)
                return;
        }
        deviceKey = juce::Uuid().toDashedString();
        f.replaceWithText (deviceKey);
    }

    void persistLicenseKey()
    {
        if (! licensecrypto::canPersistSecrets())
            return;   // nowhere safe to keep it on this build: memory only

        juce::MemoryBlock plain (licenseKey.toRawUTF8(), (size_t) licenseKey.getNumBytesAsUTF8());
        auto blob = licensecrypto::protectSecret (plain);
        if (blob.getSize() > 0)
            keyFile().replaceWithData (blob.getData(), blob.getSize());
    }

    void loadPersistedLicenseKey()
    {
        auto f = keyFile();
        if (! f.existsAsFile())
            return;
        juce::MemoryBlock blob;
        if (! f.loadFileAsData (blob))
            return;
        auto plain = licensecrypto::unprotectSecret (blob);
        if (plain.getSize() == 0)
        {
            f.deleteFile();
            return;
        }
        licenseKey = juce::String::fromUTF8 ((const char*) plain.getData(), (int) plain.getSize());
    }

    void clearLicense()
    {
        licenseKey.clear();
        keyFile().deleteFile();
        notice.clear();
        ended = false;
        dropProof();
    }

    void dropProof()
    {
        proofValid = false;
        proofExpiresAt = proofGraceUntil = proofIssuedAt = endsAt = 0;
        kind.clear();
        proofFile().deleteFile();
        recomputeLicensedFlag();
    }

    // Gives back the computer a key has just taken.
    void release (const juce::String& key)
    {
        auto* obj = new juce::DynamicObject();
        obj->setProperty ("licenseKey", key);
        obj->setProperty ("deviceKey", deviceKey);
        request ("POST", "/licenses/deactivate", juce::var (obj), {});
    }

    static juce::String whereItIsActive (const juce::var& body)
    {
        juce::StringArray names;
        if (auto* list = body.getProperty ("devices", {}).getArray())
            for (int i = 0; i < juce::jmin (4, list->size()); ++i)
                if (const auto n = list->getReference (i).getProperty ("device_name", "").toString().trim().substring (0, 40); n.isNotEmpty())
                    names.add (n);
        return "This key is already in use on " + (names.isEmpty() ? juce::String ("as many computers as it allows") : names.joinIntoString (" and "))
                 + ". Deactivate it there, or remove that computer under My Apps at amanorsac.studio.";
    }

    /**
     * Verifies a signed proof and, only if it is valid for this device and
     * this license, makes it the cached one. Returns false WITHOUT disturbing
     * any proof already held: a garbled or wrongly-signed reply must never
     * cost an already-licensed user their access mid-session.
     */
    bool adoptProof (const juce::String& signedBlob)
    {
        auto body = licensecrypto::parseAndVerifySignedBlob (signedBlob);
        if (! body.isObject())
            return false;

        // Bound to THIS device and THIS license: a proof copied to another
        // machine, or presented for a different key, verifies cryptographically
        // and then fails right here -- which is the point.
        if (body.getProperty ("deviceKey", "").toString() != deviceKey
            || body.getProperty ("licenseKey", "").toString() != licenseKey)
            return false;

        if (product::named)
        {
            const auto app = body.getProperty ("app", "").toString();
            if (app != product::appId)
            {
                refusal = app.isEmpty() ? Refusal::productNotNamed : Refusal::otherProduct;
                return false;
            }
        }

        proofExpiresAt  = (juce::int64) body.getProperty ("expiresAt", 0);
        proofGraceUntil = (juce::int64) body.getProperty ("graceUntil", 0);
        proofIssuedAt   = (juce::int64) body.getProperty ("issuedAt", 0);
        endsAt          = juce::jmax ((juce::int64) 0, (juce::int64) body.getProperty ("licenseEndsAt", 0));
        kind            = body.getProperty ("licenseKind", "").toString().substring (0, 16);
        proofValid = true;
        recomputeLicensedFlag();

        if (licensecrypto::canPersistSecrets())
        {
            juce::MemoryBlock plain (signedBlob.toRawUTF8(), (size_t) signedBlob.getNumBytesAsUTF8());
            auto enc = licensecrypto::protectSecret (plain);
            if (enc.getSize() > 0)
                proofFile().replaceWithData (enc.getData(), enc.getSize());
        }

        return true;
    }

    void loadCachedProof()
    {
        loadPersistedLicenseKey();
        if (licenseKey.isEmpty())
            return;

        auto f = proofFile();
        if (! f.existsAsFile())
            return;
        juce::MemoryBlock blob;
        if (! f.loadFileAsData (blob))
            return;
        auto plain = licensecrypto::unprotectSecret (blob);
        if (plain.getSize() == 0)
        {
            f.deleteFile();
            return;
        }
        // A cached proof that no longer verifies - superseded signing key,
        // corruption - is dead weight. Drop it so the next activation writes
        // a fresh one instead of re-reading this on every launch.
        if (! adoptProof (juce::String::fromUTF8 ((const char*) plain.getData(), (int) plain.getSize())))
            f.deleteFile();
    }

    //==========================================================================
    juce::String baseUrl;
    juce::String deviceKey;
    juce::String licenseKey;

    bool proofValid { false };
    juce::int64 proofExpiresAt { 0 }, proofGraceUntil { 0 }, proofIssuedAt { 0 }, endsAt { 0 };
    juce::String kind, notice;
    bool ended { false };                          // the server said so; asking again each hour would not change it
    enum class Refusal { none, otherProduct, productNotNamed } refusal { Refusal::none };

    // The only field the audio thread may touch - see isLicensed().
    std::atomic<bool> licensedFlag { false };

    juce::ThreadPool pool;

    JUCE_DECLARE_WEAK_REFERENCEABLE (LicenseClient)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LicenseClient)
};

} // namespace amanorsacstudio
