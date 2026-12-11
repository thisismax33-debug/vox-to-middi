#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <vector>
#include <cmath>
#include <algorithm>
#include <random>
#include <limits>

// Voice / instrument to MIDI engine. Ported from the web prototype.
namespace vm
{
constexpr double kPi = 3.14159265358979323846;
inline double nan_() { return std::numeric_limits<double>::quiet_NaN(); }
inline int mod12 (int n) { return ((n % 12) + 12) % 12; }

using Pts = std::vector<std::pair<double, double>>;

struct Settings
{
    bool voice = true;
    int keyIndex = -1;      // -1 = auto, else root * 2 + (minor ? 1 : 0)
    int snap = 0;           // 0 off, 1 soft, 2 perfect
    int many = 1;           // 0 low, 1 mid, 2 high
    int grid = 0;           // 0 off, 1 = 1/8, 2 = 1/16, 3 = 1/32
    double bpm = 120.0;
    int chord = 0;
    int octave = 0;         // -1, 0, 1
    bool tuneAuto = false;
    double fineCents = 0.0;
    bool natural = true;
};

struct Frames { std::vector<double> m, r; double level = 0, hop = 0, off = 0; };
struct RawNote { double t = 0, dur = 0, m = 0; int vel = 96; Pts pts; };
struct Note { double t = 0, d = 0; int vel = 96; std::vector<int> ps; Pts bend; };
struct Key { int root = 0; bool minor = false; };
struct Result { std::vector<Note> notes; Key key; double tuneInfo = 0; };

inline const char* noteNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
inline const char* chordNames[13] = { "off", "major", "minor", "7th", "maj7", "min7", "sus2", "sus4", "dim", "aug", "add9", "six", "power" };

inline std::vector<int> chordIntervals (int i)
{
    static const std::vector<std::vector<int>> t = { {0}, {0,4,7}, {0,3,7}, {0,4,7,10}, {0,4,7,11}, {0,3,7,10}, {0,2,7},
                                                     {0,5,7}, {0,3,6}, {0,4,8}, {0,4,7,14}, {0,4,7,9}, {0,7} };
    return t[(size_t) juce::jlimit (0, 12, i)];
}

//==============================================================================
// Pitch detection: one pitch value (MIDI note, fractional) per frame, NaN when unvoiced.
inline Frames analyzeFrames (const float* x, int len, double sr, bool voice)
{
    Frames F;
    const int f = std::max (1, (int) std::lround (sr / 11025.0));
    const int n = len / f;
    if (n < 2000) return F;

    std::vector<double> d ((size_t) n, 0.0);
    const double al = 1.0 - std::exp (-2.0 * kPi * (voice ? 1200.0 : 2200.0) / sr);
    double y1 = 0, y2 = 0;
    for (int i = 0; i < len; ++i)
    {
        y1 += al * (x[i] - y1);
        y2 += al * (y1 - y2);
        if (i % f == 0 && i / f < n) d[(size_t) (i / f)] = y2;
    }
    double mu = 0;
    for (double v : d) mu += v;
    mu /= (double) n;
    for (double& v : d) v -= mu;

    const double rate = sr / f;
    const int N = 512, H = 128;
    const int lo = (int) std::floor (rate / (voice ? 1000.0 : 2000.0));
    const int hi = (int) std::ceil (rate / (voice ? 70.0 : 60.0));
    std::vector<double> c ((size_t) hi + 2, 0.0);

    for (int p = 0; p + N + hi < n; p += H)
    {
        double e = 0;
        for (int i = 0; i < N; ++i) e += d[(size_t) (p + i)] * d[(size_t) (p + i)];
        F.r.push_back (std::sqrt (e / N));

        std::fill (c.begin(), c.end(), 0.0);
        double best = 0;
        for (int l = lo; l <= hi; ++l)
        {
            double s = 0, e2 = 0;
            for (int i = 0; i < N; ++i)
            {
                const double q = d[(size_t) (p + i + l)];
                s += d[(size_t) (p + i)] * q;
                e2 += q * q;
            }
            c[(size_t) l] = s / std::sqrt (e * e2 + 1e-9);
            best = std::max (best, c[(size_t) l]);
        }

        int lag = 0;
        if (best > 0.5)
            for (int l = lo + 1; l < hi; ++l)
                if (c[(size_t) l] >= 0.85 * best && c[(size_t) l] >= c[(size_t) l - 1] && c[(size_t) l] >= c[(size_t) l + 1]) { lag = l; break; }

        double pm = nan_();
        if (lag > 0)
        {
            const double a = c[(size_t) lag - 1], b = c[(size_t) lag], g = c[(size_t) lag + 1];
            double den = 2.0 * (a - 2.0 * b + g);
            if (den == 0.0) den = 1.0;
            const double sh = (a - g) / den;
            pm = 69.0 + 12.0 * std::log2 (rate / ((double) lag + sh) / 440.0);
        }
        F.m.push_back (pm);
    }

    if (! F.r.empty())
    {
        auto s = F.r;
        std::sort (s.begin(), s.end());
        F.level = s[(size_t) std::floor ((double) s.size() * 0.9)];
        if (F.level <= 0) F.level = s.back();
    }
    F.hop = H / rate;
    F.off = N / 2.0 / rate;
    return F;
}

//==============================================================================
inline double medianOf (std::vector<double> w)
{
    std::sort (w.begin(), w.end());
    return w[w.size() / 2];
}

// Turns frames into notes: gating, octave-error fix, splitting, stable pitch, merging.
inline std::vector<RawNote> segment (const Frames& F, const Settings& S)
{
    std::vector<RawNote> res;
    const size_t n = F.m.size();
    if (n == 0) return res;

    static const double mult[3] = { 0.2, 0.08, 0.04 }, minDs[3] = { 0.1, 0.05, 0.03 };
    const double thr = F.level * mult[juce::jlimit (0, 2, S.many)];
    const double minD = minDs[juce::jlimit (0, 2, S.many)];

    std::vector<double> v0 (n), v (n), sm (n);
    for (size_t i = 0; i < n; ++i) v0[i] = F.r[i] >= thr ? F.m[i] : nan_();

    for (size_t i = 0; i < n; ++i)
    {
        if (std::isnan (v0[i])) { v[i] = nan_(); continue; }
        std::vector<double> w;
        for (int k = -6; k <= 6; ++k)
        {
            const long j = (long) i + k;
            if (j >= 0 && j < (long) n && ! std::isnan (v0[(size_t) j])) w.push_back (v0[(size_t) j]);
        }
        const double dd = v0[i] - medianOf (w);
        v[i] = std::fabs (dd) > 10.5 ? v0[i] - 12.0 * std::round (dd / 12.0) : v0[i];
    }
    for (size_t i = 0; i < n; ++i)
    {
        if (std::isnan (v[i])) { sm[i] = nan_(); continue; }
        std::vector<double> w;
        for (int k = -2; k <= 2; ++k)
        {
            const long j = (long) i + k;
            if (j >= 0 && j < (long) n && ! std::isnan (v[(size_t) j])) w.push_back (v[(size_t) j]);
        }
        sm[i] = medianOf (w);
    }

    struct Cur { double t = 0, end = 0, sum = 0, rs = 0; std::vector<double> vals; Pts pts; };
    std::vector<Cur> segs;
    Cur cur;
    bool has = false;
    int gap = 0;
    for (size_t i = 0; i < n; ++i)
    {
        const double t = (double) i * F.hop + F.off, q = sm[i];
        if (std::isnan (q))
        {
            if (has && ++gap > 3) { segs.push_back (cur); has = false; }
            continue;
        }
        gap = 0;
        if (has && std::fabs (q - cur.sum / (double) cur.vals.size()) < 0.75)
        {
            cur.sum += q; cur.vals.push_back (q); cur.pts.push_back ({ t, q }); cur.rs += F.r[i]; cur.end = t + F.hop;
        }
        else
        {
            if (has) segs.push_back (cur);
            cur = Cur(); cur.t = t; cur.end = t + F.hop; cur.sum = q; cur.vals = { q }; cur.pts = { { t, q } }; cur.rs = F.r[i];
            has = true;
        }
    }
    if (has) segs.push_back (cur);

    std::vector<RawNote> list;
    for (auto& o : segs)
    {
        if (o.end - o.t < minD) continue;
        const int L = (int) o.vals.size();
        const int a0 = (int) std::floor (L * 0.35);
        const int a1 = std::max (a0 + 1, (int) std::ceil (L * 0.9));
        std::vector<double> mid (o.vals.begin() + a0, o.vals.begin() + std::min (a1, L));
        RawNote r;
        r.t = o.t; r.dur = o.end - o.t; r.m = medianOf (mid); r.pts = o.pts;
        r.vel = (int) std::lround (std::min (127.0, std::max (35.0, 40.0 + 65.0 * std::min (1.3, o.rs / L / F.level))));
        list.push_back (r);
    }

    std::vector<RawNote> mg;
    for (auto& o : list)
    {
        if (! mg.empty() && S.many != 2)
        {
            auto& l = mg.back();
            if (o.t - (l.t + l.dur) < 0.1 && std::fabs (o.m - l.m) < 0.5)
            {
                l.dur = o.t + o.dur - l.t; l.m = (l.m + o.m) / 2; l.pts.insert (l.pts.end(), o.pts.begin(), o.pts.end());
                l.vel = (int) std::lround ((l.vel + o.vel) / 2.0);
                continue;
            }
        }
        mg.push_back (o);
    }
    if (S.many == 2) return mg;

    for (size_t i = 0; i < mg.size(); ++i)   // slides into a note belong to that note
    {
        auto& o = mg[i];
        if (i + 1 < mg.size())
        {
            auto& nx = mg[i + 1];
            if (o.dur < 0.11 && nx.t - (o.t + o.dur) < 0.06 && std::fabs (o.m - nx.m) <= 1.8)
            {
                nx.dur = nx.t + nx.dur - o.t; nx.t = o.t;
                nx.pts.insert (nx.pts.begin(), o.pts.begin(), o.pts.end());
                nx.vel = std::max (o.vel, nx.vel);
                continue;
            }
        }
        res.push_back (o);
    }
    return res;
}

//==============================================================================
inline double corr (const double* a, const double* b, int n)
{
    double ma = 0, mb = 0;
    for (int i = 0; i < n; ++i) { ma += a[i]; mb += b[i]; }
    ma /= n; mb /= n;
    double s = 0, x = 0, y = 0;
    for (int i = 0; i < n; ++i) { s += (a[i] - ma) * (b[i] - mb); x += (a[i] - ma) * (a[i] - ma); y += (b[i] - mb) * (b[i] - mb); }
    return s / std::sqrt (x * y + 1e-9);
}

inline Key detectKey (const std::vector<RawNote>& ns)
{
    static const double KM[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    static const double Kn[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
    double h[12] = { 0 };
    for (auto& o : ns) h[mod12 ((int) std::lround (o.m))] += o.dur;
    double best = -9; Key k;
    for (int r = 0; r < 12; ++r)
        for (int mi = 0; mi < 2; ++mi)
        {
            double a[12];
            for (int i = 0; i < 12; ++i) a[i] = h[(r + i) % 12];
            const double c = corr (a, mi ? Kn : KM, 12);
            if (c > best) { best = c; k.root = r; k.minor = mi == 1; }
        }
    return k;
}

inline Result buildNotes (std::vector<RawNote> raw, const Settings& S)
{
    Result R;
    double off = 0;
    if (S.tuneAuto && ! raw.empty())
    {
        double sx = 0, sy = 0, w = 0;
        for (auto& n : raw)
        {
            const double a = 2.0 * kPi * (n.m - std::round (n.m));
            sx += n.dur * std::cos (a); sy += n.dur * std::sin (a); w += n.dur;
        }
        if (w > 0 && std::hypot (sx, sy) / w > 0.35) off = std::atan2 (sy, sx) / (2.0 * kPi);
    }
    R.tuneInfo = off;
    const double tu = off - S.fineCents / 100.0;
    for (auto& n : raw) { n.m -= tu; for (auto& p : n.pts) p.second -= tu; }

    R.key = S.keyIndex < 0 ? detectKey (raw) : Key { S.keyIndex / 2, (S.keyIndex % 2) == 1 };
    static const int MAJ[7] = { 0, 2, 4, 5, 7, 9, 11 }, MIN[7] = { 0, 2, 3, 5, 7, 8, 10 };
    bool sc[12] = { false };
    for (int i = 0; i < 7; ++i) sc[(((R.key.minor ? MIN : MAJ)[i]) + R.key.root) % 12] = true;
    auto nearest = [&] (double q)
    {
        int b = (int) std::lround (q); double bd = 9;
        for (int c = (int) std::floor (q) - 3; c <= (int) std::ceil (q) + 3; ++c)
            if (sc[mod12 (c)] && std::fabs (c - q) < bd) { bd = std::fabs (c - q); b = c; }
        return b;
    };

    const double beat = 60.0 / S.bpm;
    const double gds[4] = { 0.0, beat / 2, beat / 4, beat / 8 };
    const double gd = gds[juce::jlimit (0, 3, S.grid)];
    const auto iv = chordIntervals (S.chord);

    for (auto& o : raw)
    {
        int p = (int) std::lround (o.m);
        if (S.snap == 2 || (S.snap == 1 && ! sc[mod12 (p)] && std::fabs (o.m - p) > 0.2)) p = nearest (o.m);
        double t = o.t, d = o.dur;
        if (gd > 0)
        {
            const double s = std::round (t / gd) * gd, e = std::max (s + gd, std::round ((t + d) / gd) * gd);
            t = s; d = e - s;
        }
        p += 12 * S.octave;
        const double base = S.snap == 0 ? (double) std::lround (o.m) : o.m;
        Note n;
        n.t = t; n.d = d; n.vel = S.natural ? o.vel : 96;
        if (S.natural)
            for (size_t i = 0; i < o.pts.size(); i += 3)
                n.bend.push_back ({ o.pts[i].first - o.t, juce::jlimit (-2.0, 2.0, o.pts[i].second - base) });
        for (int i : iv) n.ps.push_back (p + i);
        R.notes.push_back (n);
    }
    return R;
}

//==============================================================================
inline void pitchRange (const std::vector<Note>& ns, double& lo, double& hi)
{
    int mn = 999, mx = -999;
    for (auto& n : ns) for (int p : n.ps) { mn = std::min (mn, p); mx = std::max (mx, p); }
    if (mn > mx) { mn = 60; mx = 72; }
    lo = mn - 1; hi = mx + 1;
    if (hi - lo < 12) { const double m = (hi + lo) / 2; lo = m - 6; hi = m + 6; }
}
inline int pieceOf (int p, double lo, double hi) { return juce::jlimit (0, 5, (int) std::floor ((p - lo) / (hi - lo + 1) * 6)); }

// sound: 0 synth, 1 guitars, 2 drums (808 style, GM drum notes on channel 10)
inline juce::MidiFile makeMidi (const std::vector<Note>& ns, double bpm, int sound)
{
    const int PPQ = 480;
    const double tps = PPQ * bpm / 60.0;
    const int ch = sound == 2 ? 10 : 1;
    juce::MidiMessageSequence seq;
    seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::lround (6e7 / bpm)));
    if (sound == 1) seq.addEvent (juce::MidiMessage::programChange (ch, 24));
    double lo, hi; pitchRange (ns, lo, hi);
    static const int gm[6] = { 36, 41, 38, 39, 42, 46 };

    for (auto& n : ns)
    {
        const double a = (double) std::llround (n.t * tps);
        const double b = std::max (a + 2.0, (double) std::llround ((n.t + n.d) * tps) - 1.0);
        if (sound != 2 && ! n.bend.empty())
        {
            for (auto& bp : n.bend)
            {
                auto m = juce::MidiMessage::pitchWheel (ch, 8192 + (int) std::lround (juce::jlimit (-2.0, 2.0, bp.second) / 2.0 * 8191.0));
                m.setTimeStamp ((double) std::llround ((n.t + bp.first) * tps)); seq.addEvent (m);
            }
            auto r = juce::MidiMessage::pitchWheel (ch, 8192); r.setTimeStamp (b + 1); seq.addEvent (r);
        }
        if (sound == 2)
        {
            auto on = juce::MidiMessage::noteOn (ch, gm[pieceOf (n.ps[0], lo, hi)], (juce::uint8) n.vel); on.setTimeStamp (a); seq.addEvent (on);
            auto off = juce::MidiMessage::noteOff (ch, gm[pieceOf (n.ps[0], lo, hi)], (juce::uint8) 0); off.setTimeStamp (a + 40); seq.addEvent (off);
        }
        else
            for (int p : n.ps)
            {
                if (p < 0 || p > 127) continue;
                auto on = juce::MidiMessage::noteOn (ch, p, (juce::uint8) juce::jlimit (1, 127, n.vel)); on.setTimeStamp (a); seq.addEvent (on);
                auto off = juce::MidiMessage::noteOff (ch, p, (juce::uint8) 0); off.setTimeStamp (b); seq.addEvent (off);
            }
    }
    seq.sort();
    seq.updateMatchedPairs();
    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (PPQ);
    mf.addTrack (seq);
    return mf;
}

//==============================================================================
// Offline preview rendering (mono) for the three sound tabs.
inline juce::AudioBuffer<float> renderPreview (const std::vector<Note>& ns, int sound, double sr, double minSeconds)
{
    double endT = minSeconds;
    for (auto& n : ns) endT = std::max (endT, n.t + n.d);
    const int len = (int) ((endT + 3.0) * sr);
    juce::AudioBuffer<float> out (1, std::max (1, len));
    out.clear();
    float* o = out.getWritePointer (0);
    std::mt19937 rng (1);
    std::uniform_real_distribution<double> uni (-1.0, 1.0);
    double lo, hi; pitchRange (ns, lo, hi);

    auto noiseBurst = [&] (int a, double dec, double hp, double lp, double gain)
    {
        const double ah = 1.0 - std::exp (-2 * kPi * hp / sr), al = 1.0 - std::exp (-2 * kPi * lp / sr);
        double s1 = 0, s2 = 0;
        const int cnt = (int) (dec * sr);
        for (int i = 0; i < cnt && a + i < len; ++i)
        {
            const double x = uni (rng);
            s1 += ah * (x - s1);
            const double y = x - s1;
            s2 += al * (y - s2);
            o[a + i] += (float) (gain * s2 * std::exp (-7.0 * i / sr / dec));
        }
    };
    auto tone = [&] (int a, double f0, double f1, double rate, double dec, double gain, bool tri)
    {
        double ph = 0;
        const int cnt = (int) (dec * sr);
        for (int i = 0; i < cnt && a + i < len; ++i)
        {
            const double t = i / sr, f = f1 + (f0 - f1) * std::exp (-t * rate);
            ph += f / sr; ph -= std::floor (ph);
            const double w = tri ? 4.0 * std::fabs (ph - 0.5) - 1.0 : std::sin (2 * kPi * ph);
            o[a + i] += (float) (gain * w * std::exp (-7.0 * t / dec));
        }
    };

    for (auto& n : ns)
    {
        const int a0 = (int) (n.t * sr);
        const double v = (double) n.vel / 100.0;
        if (sound == 2)
        {
            const int pc = pieceOf (n.ps[0], lo, hi), g = 1;
            const double gain = 0.6 * std::min (1.2, v) * g;
            if (pc == 0) { tone (a0, 170, 42, 9, 0.9, gain, false); tone (a0, 52, 48, 1, 0.9, gain * 0.7, false); }
            else if (pc == 1) tone (a0, 130, 75, 12, 0.4, gain, false);
            else if (pc == 2) { tone (a0, 230, 160, 20, 0.18, gain * 0.7, true); noiseBurst (a0, 0.22, 1800, 9000, gain * 1.6); }
            else if (pc == 3) { for (double x : { 0.0, 0.011, 0.022 }) noiseBurst (a0 + (int) (x * sr), 0.03, 900, 4500, gain * 2.0); noiseBurst (a0 + (int) (0.033 * sr), 0.18, 900, 4500, gain * 2.0); }
            else if (pc == 4) noiseBurst (a0, 0.06, 7500, 15000, gain * 1.5);
            else noiseBurst (a0, 0.35, 7000, 15000, gain * 1.5);
            continue;
        }
        int idx = 0;
        const double vol = v / std::sqrt ((double) n.ps.size());
        for (int p : n.ps)
        {
            const int a = a0 + (int) (idx++ * 0.018 * sr * (sound == 1 ? 1 : 0));
            const double f0 = 440.0 * std::pow (2.0, (p - 69) / 12.0);
            if (sound == 1)
            {
                const int N = std::max (2, (int) std::lround (sr / f0));
                const double ring = std::min (2.5, std::max (0.8, n.d + 0.6));
                std::vector<double> r ((size_t) N);
                for (auto& x : r) x = uni (rng);
                for (size_t i = 1; i < r.size(); ++i) r[i] = (r[i] + r[i - 1]) / 2;
                const int cnt = (int) (ring * sr), endS = (int) (n.d * sr);
                int j = 0;
                for (int i = 0; i < cnt && a + i < len; ++i)
                {
                    const int k = (j + 1) % N;
                    double env = i > endS ? std::exp (-(double) (i - endS) / sr / 0.07) : 1.0;
                    o[a + i] += (float) (r[(size_t) j] * 1.5 * 0.9 * vol * env);
                    r[(size_t) j] = 0.5 * (r[(size_t) j] + r[(size_t) k]) * 0.998;
                    j = k;
                }
            }
            else
            {
                double ph = 0;
                const int cnt = (int) ((n.d + 0.06) * sr);
                for (int i = 0; i < cnt && a + i < len; ++i)
                {
                    const double t = i / sr;
                    double bend = 0;
                    if (! n.bend.empty())
                    {
                        size_t k = 0;
                        while (k + 1 < n.bend.size() && n.bend[k + 1].first < t) ++k;
                        if (k + 1 < n.bend.size() && t > n.bend[k].first)
                        {
                            const double u = (t - n.bend[k].first) / std::max (1e-6, n.bend[k + 1].first - n.bend[k].first);
                            bend = n.bend[k].second + u * (n.bend[k + 1].second - n.bend[k].second);
                        }
                        else bend = n.bend[k].second;
                    }
                    ph += f0 * std::pow (2.0, bend / 12.0) / sr; ph -= std::floor (ph);
                    const double w = 4.0 * std::fabs (ph - 0.5) - 1.0;
                    const double env = std::min (1.0, t / 0.02) * (t > n.d ? std::max (0.0, 1.0 - (t - n.d) / 0.06) : 1.0);
                    o[a + i] += (float) (0.2 * vol * w * env);
                }
            }
        }
    }
    float peak = 0;
    for (int i = 0; i < len; ++i) peak = std::max (peak, std::fabs (o[i]));
    if (peak > 0.0f) out.applyGain (0.6f / peak);   // same loudness for every sound
    return out;
}
} // namespace vm
