#pragma once
//==============================================================================
// SumAlign - the session hub (Phase 3): every SumAlign instance in the DAW process registers here.
// Plain C++ (no JUCE), so it can move into The Gate later.
//
//   audio threads:  push (member, host timeline position, mono samples)  ->  per-member lock-free rings
//   hub thread:     drain rings -> line all tracks up by timeline position -> NetworkEstimator (in sync)
//                   -> every ~2 s: pair estimates -> solveSession -> results per member
//   message threads: start / finish / cancel, REF, names, read results (each instance applies its own)
//
// Tracks are lined up by the host's timeline position, so SumAlign should sit first in each track's
// chain (a plug-in with latency before it would shift that track). The hub lives as long as at least one
// instance holds it; the last one to leave stops its thread.
//==============================================================================

#include "AlignNetwork.h"
#include "AlignCore.h"

#include <map>
#include <memory>
#include <string>

namespace sa
{

class AlignHub
{
public:
    enum class State { idle, listening, done };

    struct MemberView
    {
        int id = 0;
        std::string name;
        bool ref = false;
        int group = -1;           // the user's setting: -1 Auto, -2 Off, 0..7 = A..H
        int set = kSetAuto;       // the user's setting: kSetAuto (by name), -1 none, 0..7 = Set 1..8
        int setId = -1;           // the set it's actually in (-1 none; 0..7 manual; >= 100 from the name)
        std::string setLabel;     // "Set 3", "Snare", "Rack 1"...; empty = none
        Family family = Family::unknown;   // from the name
        bool nameSaysBus = false; // the name looks like a bus/effect: an Auto instance sits out
        bool nameSaysTrigger = false; // a trigger/sample track: an Auto instance sits out
        bool off() const { return group == -2 || (group == -1 && (nameSaysBus || nameSaysTrigger)); }
        bool live = false;        // has sent audio during this ALIGN
        int hits = 0;
        TrackAlign result;        // valid when the hub's state is done (or as a preview while listening)
    };

    struct Status
    {
        State state = State::idle;
        double progress = 0.0;
        double heardSeconds = 0.0;
        bool playing = false;     // audio arrived recently
        int groups = 0;
        std::vector<MemberView> members;
        int id = 0;               // increments with every finished ALIGN (and every re-solve after a settings change)
        bool fromSettings = false;// the latest result was re-solved from the last ALIGN's measurements (group/set/REF changed)
    };

    static constexpr int    kSetAuto      = -2;     // Set setting: from the track name (kick / snare / each tom)
    static constexpr double kMinSeconds   = 10.0;   // audio before it may finish on its own
    static constexpr double kWeakSeconds  = 25.0;   // after this, unsure tracks still changing don't hold up the finish
    static constexpr double kEvalSeconds  = 1.0;    // solve after every this much new audio
    static constexpr double kMaxSeconds   = 180.0;
    static constexpr int    kStableEvals  = 3;      // unchanged results this many times in a row (~1 s apart)
    static constexpr double kStrongSure   = 0.8;    // a track this sure must have settled before it finishes

    // one hub per process
    static std::shared_ptr<AlignHub> get()
    {
        static std::mutex m;
        static std::weak_ptr<AlignHub> weak;
        std::lock_guard<std::mutex> lk (m);
        auto s = weak.lock();
        if (! s) { s = std::shared_ptr<AlignHub> (new AlignHub()); weak = s; }
        return s;
    }

    ~AlignHub()
    {
        {
            std::lock_guard<std::mutex> lk (mtx);
            quit = true;
            cv.notify_all();
        }
        if (worker.joinable()) worker.join();
    }

    //--- members (message thread) ----------------------------------------------------------
    // returns 0 when the session is full (kMaxMembers)
    int join (const std::string& name)
    {
        std::lock_guard<std::mutex> lk (mtx);
        for (auto& m : pool)
        {
            if (m.used.load()) continue;
            if (! m.allocated) { m.ring.prepare (1 << 18); m.allocated = true; }   // ~5 s at 48 kHz of slack
            m.ring.clear();
            m.id = nextId++;
            m.name = name;
            m.group = -1;
            m.set = kSetAuto;
            m.local.clear(); m.hasData = false;
            m.used.store (true, std::memory_order_release);
            return m.id;
        }
        return 0;
    }

    void leave (int id)
    {
        std::unique_lock<std::mutex> lk (mtx);
        cv.wait (lk, [this] { return ! busy; });
        if (auto* m = find (id)) m->used.store (false, std::memory_order_release);
        if (refId == id) refId = -1;
    }

    void setName (int id, const std::string& name)
    {
        std::lock_guard<std::mutex> lk (mtx);
        if (auto* m = find (id)) if (m->name != name) { m->name = name; settingsChangedLocked(); }   // the name drives Auto group/set
    }
    // the user's settings of any member (for the session list, which can edit other instances)
    int groupOf (int id) const { std::lock_guard<std::mutex> lk (mtx); for (auto& m : pool) if (m.used.load() && m.id == id) return m.group; return -1; }
    int setOf (int id) const   { std::lock_guard<std::mutex> lk (mtx); for (auto& m : pool) if (m.used.load() && m.id == id) return m.set; return kSetAuto; }
    bool isRef (int id) const  { std::lock_guard<std::mutex> lk (mtx); return refId == id && id != 0; }
    // -1 = Auto, -2 = Off, 0..7 = manual group A..H
    // Changing a group, set or the REF after an ALIGN re-solves the session from that ALIGN's measurements
    // (no need to play the song again): the list and every instance's Delay/Polarity follow within ~50 ms.
    void setGroup (int id, int g)
    {
        std::lock_guard<std::mutex> lk (mtx);
        if (auto* m = find (id)) { g = std::clamp (g, -2, 7); if (m->group != g) { m->group = g; settingsChangedLocked(); } }
    }
    // kSetAuto = from the name, -1 = none, 0..7 = Set 1..8
    void setSet (int id, int s)
    {
        std::lock_guard<std::mutex> lk (mtx);
        if (auto* m = find (id)) { s = std::clamp (s, kSetAuto, 7); if (m->set != s) { m->set = s; settingsChangedLocked(); } }
    }
    void setRef (int id, bool on)
    {
        std::lock_guard<std::mutex> lk (mtx);
        const int r = on ? id : (refId == id ? -1 : refId);
        if (r != refId) { refId = r; settingsChangedLocked(); }
    }
    int  numMembers() const                         { std::lock_guard<std::mutex> lk (mtx); int c = 0; for (auto& m : pool) c += m.used.load() ? 1 : 0; return c; }

    //--- audio thread ------------------------------------------------------------------------
    bool isListening() const noexcept { return listening.load (std::memory_order_acquire); }

    // timelinePos: the host's sample position of mono[0]. Never blocks or allocates.
    void push (int id, long long timelinePos, const float* mono, int n, double sampleRate) noexcept
    {
        if (! isListening() || sampleRate != hubRate.load (std::memory_order_relaxed)) return;
        // the pool never moves or shrinks, so this lookup needs no lock
        for (auto& m : pool)
            if (m.used.load (std::memory_order_acquire) && m.id == id) { m.ring.push (timelinePos, mono, n); return; }
    }

    //--- ALIGN (message thread) ---------------------------------------------------------------
    void start (double sampleRate, int maxLagSamples)
    {
        std::unique_lock<std::mutex> lk (mtx);
        if (! worker.joinable()) worker = std::thread ([this] { loop(); });
        listening.store (false);
        cv.wait (lk, [this] { return ! busy; });
        sr = sampleRate;
        maxLag = maxLagSamples;
        hubRate.store (sampleRate);
        slots.clear();
        for (auto& m : pool)
            if (m.used.load()) { m.ring.clear(); m.local.clear(); m.localStart = 0; m.hasData = false; m.lastSeen = 0; slots.push_back (m.id); }
        est.prepare (sr, maxLag, (int) slots.size());
        fed = -1; heard = 0; stable = 0; stableStrong = 0; quiet = 0; lastResult.clear();
        settingsDirty = false;
        status.fromSettings = false;
        status.state = State::listening;
        status.progress = 0.0;
        status.heardSeconds = 0.0;
        status.groups = 0;
        results.assign (slots.size(), TrackAlign {});
        stopReq = false;
        listening.store (true, std::memory_order_release);
        cv.notify_all();
    }

    void finishNow() { std::lock_guard<std::mutex> lk (mtx); if (status.state == State::listening) stopReq = true; cv.notify_all(); }

    void cancel()
    {
        listening.store (false);
        std::lock_guard<std::mutex> lk (mtx);
        status.state = State::idle;
    }

    Status getStatus() const
    {
        std::lock_guard<std::mutex> lk (mtx);
        Status s = status;
        s.members.clear();
        for (auto& mm : pool)
        {
            if (! mm.used.load()) continue;
            const Member* m = &mm;
            MemberView v;
            v.id = m->id; v.name = m->name; v.ref = refId == m->id; v.group = m->group; v.set = m->set;
            const auto ni = classifyTrackName (m->name);
            v.family = ni.family; v.nameSaysBus = ni.bus; v.nameSaysTrigger = ni.trigger;
            v.set = m->set;
            v.setId = effectiveSet (*m);
            v.setLabel = setLabelOf (*m);
            for (size_t k = 0; k < slots.size(); ++k)
                if (slots[k] == m->id)
                {
                    v.live = m->hasData;
                    v.hits = k < (size_t) est.numTracks() ? est.hitsOf ((int) k) : 0;
                    if (k < results.size()) v.result = results[k];
                }
            if (v.off() && v.result.group < 0) v.result.why = LeftAlone::off;
            s.members.push_back (v);
        }
        // an Auto set with only one track in the session isn't a set (one kick mic, one tom)
        for (auto& v : s.members)
        {
            if (v.set != kSetAuto || v.setId < 0) continue;
            int n = 0;
            for (auto& o : s.members) n += (o.setId == v.setId && ! o.off()) ? 1 : 0;
            if (n < 2 || v.off()) { v.setId = -1; v.setLabel.clear(); }
        }
        return s;
    }

    // unthreaded use (tests, tools): run one hub pass now
    void pumpForTests() { std::unique_lock<std::mutex> lk (mtx); passLocked (lk); }

private:
    AlignHub() = default;

    // ring of (timeline position, sample) runs: one SPSC float ring + a ring of run headers
    struct TimedRing
    {
        struct Run { long long t0; int len; };
        void prepare (int cap)
        {
            samples.prepare (cap);
            runs.assign (4096, Run {});
            rw.store (0); rr.store (0);
        }
        void clear() { samples.clear(); rw.store (0); rr.store (0); }
        void push (long long t0, const float* x, int n) noexcept
        {
            const size_t w = rw.load (std::memory_order_relaxed), r = rr.load (std::memory_order_acquire);
            if (w - r >= runs.size()) return;                       // header ring full: drop
            const int before = samples.dropped.load();
            samples.push (x, x, n);                                 // CaptureRing stores pairs; we use one side
            const int lost = samples.dropped.load() - before;
            if (lost >= n) return;
            runs[w % runs.size()] = { t0, n - lost };
            rw.store (w + 1, std::memory_order_release);
        }
        bool pop (Run& run, std::vector<float>& out, std::vector<float>& scratch)
        {
            const size_t r = rr.load (std::memory_order_relaxed), w = rw.load (std::memory_order_acquire);
            if (r == w) return false;
            run = runs[r % runs.size()];
            out.resize ((size_t) run.len); scratch.resize ((size_t) run.len);
            int got = 0;
            while (got < run.len) { const int k = samples.pop (out.data() + got, scratch.data() + got, run.len - got); if (k <= 0) break; got += k; }
            run.len = got;
            rr.store (r + 1, std::memory_order_release);
            return true;
        }
        CaptureRing samples;
        std::vector<Run> runs;
        std::atomic<size_t> rw { 0 }, rr { 0 };
    };

    struct Member
    {
        std::atomic<bool> used { false };
        bool allocated = false;
        int id = 0;
        std::string name;
        int group = -1;
        int set = -1;
        TimedRing ring;
        std::vector<float> local;     // contiguous audio starting at localStart (timeline samples)
        long long localStart = 0;
        bool hasData = false;
        long long lastSeen = 0;       // timeline end of the latest audio
    };

    Member* find (int id) { for (auto& m : pool) if (m.used.load() && m.id == id) return &m; return nullptr; }

    // Auto sets: one id per drum named in the session ("kick", "snare", "rack1"...), stable while the hub lives
    int autoSetId (const std::string& key) const
    {
        if (key.empty()) return -1;
        auto it = autoIds.find (key);
        if (it != autoIds.end()) return it->second;
        const int id = 100 + (int) autoIds.size();
        autoIds.emplace (key, id);
        return id;
    }
    int effectiveSet (const Member& m) const
    {
        if (m.set >= 0) return m.set;
        if (m.set == kSetAuto) return autoSetId (drumPieceKey (m.name));
        return -1;
    }
    std::string setLabelOf (const Member& m) const
    {
        if (m.set >= 0) return "Set " + std::to_string (m.set + 1);
        if (m.set == kSetAuto) return drumPieceLabel (drumPieceKey (m.name));
        return {};
    }

    void loop()
    {
        std::unique_lock<std::mutex> lk (mtx);
        while (! quit)
        {
            cv.wait_for (lk, std::chrono::milliseconds (50));
            if (quit) break;
            passLocked (lk);
        }
    }

    void settingsChangedLocked()
    {
        if (status.state == State::done && ! slots.empty()) { settingsDirty = true; cv.notify_all(); }
    }

    // what the members' settings and names say, per estimator slot (call with the lock held)
    SessionHints hintsLocked (const std::vector<Member*>& live) const
    {
        SessionHints hints;
        hints.group.assign (slots.size(), -2);        // a slot whose instance has gone: off
        hints.family.assign (slots.size(), Family::unknown);
        hints.set.assign (slots.size(), -1);
        for (size_t k = 0; k < slots.size(); ++k)
            for (auto* m : live)
                if (m->id == slots[k])
                {
                    const auto ni = classifyTrackName (m->name);
                    hints.group[k] = (m->group == -1 && (ni.bus || ni.trigger)) ? -2 : m->group;
                    hints.family[k] = ni.family;
                    hints.set[k] = effectiveSet (*m);
                }
        return hints;
    }

    // runs without the lock (the estimator is only touched by the hub thread)
    std::vector<TrackAlign> solveUnlocked (const SessionHints& hints, int refSnap, const std::vector<char>& hasData)
    {
        const auto edges = est.directedEdges();
        int ref = -1;
        for (size_t k = 0; k < slots.size(); ++k) if (slots[k] == refSnap) ref = (int) k;
        auto res = solveSession ((int) slots.size(), edges, ref, (double) maxLag, hints);
        for (size_t k = 0; k < res.size(); ++k)
            if (res[k].group < 0 && res[k].why != LeftAlone::off && ! hasData[k])
                res[k].why = LeftAlone::noAudio;
        return res;
    }

    // after an ALIGN finished, a group/set/REF changed: solve again from the same measurements
    void resolveLocked (std::unique_lock<std::mutex>& lk)
    {
        busy = true;
        settingsDirty = false;
        std::vector<Member*> live;
        for (auto& m : pool) if (m.used.load()) live.push_back (&m);
        const auto hints = hintsLocked (live);
        const int refSnap = refId;
        std::vector<char> hasData (slots.size(), 0);
        for (size_t k = 0; k < slots.size(); ++k)
            for (auto* m : live) if (m->id == slots[k]) hasData[k] = m->hasData ? 1 : 0;
        lk.unlock();
        auto res = solveUnlocked (hints, refSnap, hasData);
        lk.lock();
        busy = false;
        cv.notify_all();
        if (status.state != State::done) return;
        results = res;
        int g = -1; for (auto& r : res) g = std::max (g, r.group);
        status.groups = g + 1;
        status.fromSettings = true;
        ++status.id;
    }

    void passLocked (std::unique_lock<std::mutex>& lk)
    {
        if (busy) return;
        if (status.state == State::done && settingsDirty) { resolveLocked (lk); return; }
        if (status.state != State::listening) return;
        busy = true;
        const bool stop = stopReq; stopReq = false;
        const int refSnap = refId;
        std::vector<Member*> live;
        for (auto& m : pool) if (m.used.load()) live.push_back (&m);
        const SessionHints hints = hintsLocked (live);
        lk.unlock();

        // 1) drain each member's ring into its contiguous local buffer
        bool any = false;
        std::vector<float> tmp, scratch;
        for (auto* m : live)
        {
            TimedRing::Run run;
            while (m->ring.pop (run, tmp, scratch))
            {
                if (run.len <= 0) continue;
                any = true;
                if (! m->hasData || run.t0 != m->localStart + (long long) m->local.size())
                {
                    // first audio, or a jump/gap: start this member's run again
                    m->local.assign (tmp.begin(), tmp.begin() + run.len);
                    m->localStart = run.t0;
                    m->hasData = true;
                }
                else m->local.insert (m->local.end(), tmp.begin(), tmp.begin() + run.len);
                m->lastSeen = run.t0 + run.len;
            }
        }
        if (any) quiet = 0; else ++quiet;

        // 2) the range every live member covers; feed it to the estimator in sync
        long long newest = 0;
        for (auto* m : live) if (m->hasData) newest = std::max (newest, m->lastSeen);
        long long from = -1, to = (1LL << 62);
        std::vector<Member*> bySlot (slots.size(), nullptr);
        for (size_t k = 0; k < slots.size(); ++k)
            for (auto* m : live) if (m->id == slots[k]) bySlot[k] = m;
        for (size_t k = 0; k < bySlot.size(); ++k)
        {
            auto* m = bySlot[k];
            if (m == nullptr || hints.off ((int) k) || ! m->hasData || m->lastSeen < newest - (long long) (1.5 * sr)) continue;   // not live / sitting out
            from = std::max (from, m->localStart);
            to = std::min (to, m->localStart + (long long) m->local.size());
        }
        if (from >= 0 && to > from)
        {
            if (fed >= 0 && from != fed) est.breakStream();   // transport jumped / a gap
            const int count = (int) (to - from);
            std::vector<const float*> ptr (slots.size(), nullptr);
            for (size_t k = 0; k < slots.size(); ++k)
            {
                auto* m = bySlot[k];
                if (m != nullptr && ! hints.off ((int) k) && m->hasData && m->localStart <= from && m->localStart + (long long) m->local.size() >= to)
                    ptr[k] = m->local.data() + (from - m->localStart);
            }
            for (int pos = 0; pos < count; pos += 4096)
            {
                const int n = std::min (4096, count - pos);
                est.feed (ptr.data(), n);
                for (auto& p : ptr) if (p != nullptr) p += n;
            }
            heard += count;
            fed = to;
            // drop what's been fed
            for (auto* m : bySlot)
                if (m != nullptr && m->hasData && to > m->localStart)
                {
                    const long long cut = std::min<long long> (to - m->localStart, (long long) m->local.size());
                    m->local.erase (m->local.begin(), m->local.begin() + cut);
                    m->localStart += cut;
                }
        }
        // members that keep sending but are never in range (e.g. far behind) don't block forever: trim to 10 s
        for (auto* m : live)
            if (m->local.size() > (size_t) (10.0 * sr))
            {
                const size_t cut = m->local.size() - (size_t) (10.0 * sr);
                m->local.erase (m->local.begin(), m->local.begin() + (long long) cut);
                m->localStart += (long long) cut;
            }

        // 3) every ~2 s of new audio (or when asked to stop): solve
        std::vector<TrackAlign> res;
        const bool evaluate = stop || heard - lastEval >= (long long) (kEvalSeconds * sr) || (quiet == 30 && heard > lastEval);
        if (evaluate)
        {
            lastEval = heard;
            std::vector<char> hasData (slots.size(), 0);
            for (size_t k = 0; k < slots.size(); ++k) hasData[k] = (bySlot[k] != nullptr && bySlot[k]->hasData) ? 1 : 0;
            res = solveUnlocked (hints, refSnap, hasData);
        }

        lk.lock();
        busy = false;
        cv.notify_all();
        if (status.state != State::listening) return;
        status.heardSeconds = (double) heard / sr;
        status.playing = quiet < 30;   // audio within the last ~1.5 s
        if (evaluate)
        {
            // settled: every track the same as last time; strong: every confident track the same
            // (an unsure kick or floor tom that keeps changing shouldn't hold up the finish for long)
            const bool sizes = res.size() == lastResult.size();
            bool same = sizes, strongSame = sizes;
            for (size_t k = 0; sizes && k < res.size(); ++k)
            {
                const auto& r = res[k]; const auto& o = lastResult[k];
                const bool eq = r.group >= 0 ? (o.group >= 0 && r.letter == o.letter && r.polarity == o.polarity && std::abs (r.delaySamples - o.delaySamples) <= 1.0)
                                             : o.group < 0;
                same = same && eq;
                auto strong = [] (const TrackAlign& t) { return t.group >= 0 && (t.anchor || t.sure >= kStrongSure); };
                if (strong (r) || strong (o)) strongSame = strongSame && eq;
            }
            int nStrong = 0;
            for (auto& r : res) if (r.group >= 0 && ! r.anchor && r.sure >= kStrongSure) ++nStrong;
            stable = same ? stable + 1 : 0;
            stableStrong = (strongSame && nStrong > 0) ? stableStrong + 1 : 0;   // something must be confidently aligned
            lastResult = res;
            results = res;
            status.fromSettings = false;
            int g = -1; for (auto& r : res) g = std::max (g, r.group);
            status.groups = g + 1;
        }
        status.progress = std::max (status.progress, std::min (0.99, 0.6 * std::min (1.0, status.heardSeconds / kMinSeconds) + 0.13 * stableStrong));
        const bool enough = status.heardSeconds >= kMinSeconds && status.groups > 0;
        const bool settled = enough && ((stableStrong >= kStableEvals && (stable >= kStableEvals || status.heardSeconds >= kWeakSeconds))
                                        || (stable >= kStableEvals && status.heardSeconds >= kWeakSeconds));
        const bool stoppedPlaying = quiet >= 40 && status.heardSeconds >= 0.5 * kMinSeconds && status.groups > 0;
        if (settled || stop || stoppedPlaying || status.heardSeconds >= kMaxSeconds)
        {
            listening.store (false, std::memory_order_release);
            status.state = State::done;
            status.progress = 1.0;
            ++status.id;
        }
    }

    mutable std::mutex mtx;
    std::condition_variable cv;
    std::thread worker;
    bool quit = false, busy = false, stopReq = false, settingsDirty = false;
    std::atomic<bool> listening { false };
    std::atomic<double> hubRate { 0.0 };

    static constexpr int kMaxMembers = 64;
    std::array<Member, kMaxMembers> pool;
    int nextId = 1, refId = -1;
    mutable std::map<std::string, int> autoIds;   // Auto set ids by drum (guarded by mtx)

    double sr = 48000.0;
    int maxLag = 1440;
    std::vector<int> slots;            // member id per estimator track, fixed for one ALIGN
    NetworkEstimator est;
    long long fed = -1, heard = 0, lastEval = 0;
    int stable = 0, stableStrong = 0, quiet = 0;
    std::vector<TrackAlign> results, lastResult;
    Status status;
};

} // namespace sa
