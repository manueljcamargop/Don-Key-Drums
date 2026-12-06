// Don - Key Drums
// Copyright (C) 2026 Don - Key Drums contributors
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "SfzParser.h"

#include <set>

namespace dkd
{
namespace
{
bool isIdentChar (juce::juce_wchar c) noexcept
{
    return juce::CharacterFunctions::isLetterOrDigit (c) || c == '_';
}

juce::String stripComments (const juce::String& text)
{
    juce::String out;
    out.preallocateBytes ((size_t) text.getNumBytesAsUTF8());
    auto p = text.getCharPointer();
    bool inBlock = false;

    while (! p.isEmpty())
    {
        const auto c = *p;
        if (inBlock)
        {
            if (c == '*' && *(p + 1) == '/')
            {
                inBlock = false;
                p += 2;
                continue;
            }
            if (c == '\n')
                out << '\n';
            ++p;
            continue;
        }
        if (c == '/' && *(p + 1) == '/')
        {
            while (! p.isEmpty() && *p != '\n')
                ++p;
            continue;
        }
        if (c == '/' && *(p + 1) == '*')
        {
            inBlock = true;
            p += 2;
            continue;
        }
        out << juce::String::charToString (c);
        ++p;
    }
    return out;
}

enum class Target { amplitude, volume, pan, tune, offset, delay, cutoff };

struct OpList
{
    std::vector<std::pair<juce::String, juce::String>> ops;
    void clear() { ops.clear(); }
    void add (const juce::String& n, const juce::String& v) { ops.emplace_back (n, v); }
};

class Builder
{
public:
    Builder (ParsedSfz& r, const juce::File& root) : result (r), rootFile (root)
    {
        rootDir = root.getParentDirectory();
        result.ccDefaults.fill (0.0f);
        result.ccDefaults[7] = 100.0f / 127.0f;
        result.ccDefaults[10] = 0.5f;
        result.ccDefaults[11] = 1.0f;
    }

    void processFile (const juce::File& f, int depth)
    {
        if (depth > 32)
        {
            warn ("Include depth exceeded at " + f.getFullPathName());
            return;
        }
        if (! f.existsAsFile())
        {
            warn ("Missing file: " + f.getFullPathName());
            return;
        }
        processText (f.loadFileAsString(), f, depth);
    }

    void processText (const juce::String& rawText, const juce::File& currentFile, int depth)
    {
        const auto text = stripComments (rawText);
        juce::StringArray lines;
        lines.addLines (text);

        for (auto line : lines)
            processLine (line, currentFile, depth);
    }

    void finish()
    {
        flushPending();
    }

private:
    ParsedSfz& result;
    juce::File rootFile, rootDir;
    std::vector<std::pair<juce::String, juce::String>> defines; // sorted longest first
    OpList globalOps, masterOps, groupOps, regionOps, curveOps;
    enum class Mode { none, control, global, master, group, region, curve, ignored } mode = Mode::none;
    juce::String defaultPath;
    int scopeCounter = 0;
    std::set<juce::String> unknown;

    void warn (const juce::String& s)
    {
        if (result.warnings.size() < 200)
            result.warnings.add (s);
    }

    // ---- variables ------------------------------------------------------
    void define (const juce::String& name, const juce::String& value)
    {
        for (auto& d : defines)
        {
            if (d.first == name)
            {
                d.second = value;
                return;
            }
        }
        defines.emplace_back (name, value);
        std::stable_sort (defines.begin(), defines.end(),
                          [] (const auto& a, const auto& b) { return a.first.length() > b.first.length(); });
    }

    juce::String expand (const juce::String& s) const
    {
        if (! s.containsChar ('$'))
            return s;

        juce::String out;
        int i = 0;
        const int n = s.length();
        while (i < n)
        {
            const auto c = s[i];
            if (c != '$')
            {
                out << juce::String::charToString (c);
                ++i;
                continue;
            }
            int j = i + 1;
            while (j < n && isIdentChar (s[j]))
                ++j;
            const auto ident = s.substring (i, j); // includes '$'
            bool matched = false;
            for (const auto& d : defines) // longest first
            {
                if (ident.startsWith (d.first))
                {
                    out << d.second;
                    i += d.first.length();
                    matched = true;
                    break;
                }
            }
            if (! matched)
            {
                out << "$";
                ++i;
            }
        }
        return out;
    }

    // ---- line processing -------------------------------------------------
    void processLine (juce::String line, const juce::File& currentFile, int depth)
    {
        while (line.isNotEmpty())
        {
            const int di = line.indexOf ("#define");
            const int ii = line.indexOf ("#include");
            int pos = -1;
            if (di >= 0 && (ii < 0 || di < ii))
                pos = di;
            else if (ii >= 0)
                pos = ii;

            if (pos < 0)
            {
                parseSegment (expand (line));
                return;
            }

            if (pos > 0)
                parseSegment (expand (line.substring (0, pos)));

            if (pos == di)
            {
                auto rest = line.substring (pos + 7).trimStart();
                const auto name = rest.upToFirstOccurrenceOf (" ", false, false).upToFirstOccurrenceOf ("\t", false, false);
                rest = rest.substring (name.length()).trimStart();
                auto value = rest;
                int k = 0;
                while (k < value.length() && ! juce::CharacterFunctions::isWhitespace (value[k]))
                    ++k;
                const auto v = value.substring (0, k);
                if (name.startsWithChar ('$'))
                    define (name, expand (v));
                else
                    warn ("Bad #define: " + line);
                line = value.substring (k);
            }
            else
            {
                auto rest = line.substring (pos + 8).trimStart();
                if (! rest.startsWithChar ('"'))
                {
                    warn ("Bad #include: " + line);
                    return;
                }
                const int close = rest.indexOfChar (1, '"');
                if (close < 0)
                {
                    warn ("Bad #include: " + line);
                    return;
                }
                const auto rel = expand (rest.substring (1, close)).replaceCharacter ('\\', '/');
                auto f = rootDir.getChildFile (rel);
                if (! f.existsAsFile())
                    f = currentFile.getParentDirectory().getChildFile (rel);
                processFile (f, depth + 1);
                line = rest.substring (close + 1);
            }
        }
    }

    static int findValueEnd (const juce::String& s, int from)
    {
        const int n = s.length();
        for (int i = from; i < n; ++i)
        {
            const auto c = s[i];
            if (c == '<')
                return i;
            if (juce::CharacterFunctions::isWhitespace (c))
            {
                int j = i;
                while (j < n && juce::CharacterFunctions::isWhitespace (s[j]))
                    ++j;
                if (j < n && s[j] == '<')
                    return i;
                int k = j;
                while (k < n && isIdentChar (s[k]))
                    ++k;
                if (k > j && k < n && s[k] == '=')
                    return i;
            }
        }
        return n;
    }

    void parseSegment (const juce::String& s)
    {
        const int n = s.length();
        int i = 0;
        while (i < n)
        {
            while (i < n && juce::CharacterFunctions::isWhitespace (s[i]))
                ++i;
            if (i >= n)
                break;

            if (s[i] == '<')
            {
                const int close = s.indexOfChar (i, '>');
                if (close < 0)
                {
                    warn ("Unterminated header: " + s);
                    return;
                }
                header (s.substring (i + 1, close).trim().toLowerCase());
                i = close + 1;
                continue;
            }

            const int eq = s.indexOfChar (i, '=');
            if (eq < 0)
            {
                warn ("Stray text: " + s.substring (i).trim());
                return;
            }
            auto name = s.substring (i, eq).trim();
            if (name.containsAnyOf (" \t"))
            {
                warn ("Stray text: " + name);
                name = name.fromLastOccurrenceOf (" ", false, false).trim();
            }
            const int vEnd = findValueEnd (s, eq + 1);
            const auto value = s.substring (eq + 1, vEnd).trim();
            opcode (name, value);
            i = vEnd;
        }
    }

    // ---- headers ---------------------------------------------------------
    void header (const juce::String& h)
    {
        flushPending();

        if (h == "control")
            mode = Mode::control;
        else if (h == "global")
        {
            mode = Mode::global;
            globalOps.clear();
            masterOps.clear();
            groupOps.clear();
            ++scopeCounter;
        }
        else if (h == "master")
        {
            mode = Mode::master;
            masterOps.clear();
            groupOps.clear();
            ++scopeCounter;
        }
        else if (h == "group")
        {
            mode = Mode::group;
            groupOps.clear();
            ++scopeCounter;
        }
        else if (h == "region")
        {
            mode = Mode::region;
            regionOps.clear();
        }
        else if (h == "curve")
        {
            mode = Mode::curve;
            curveOps.clear();
        }
        else
        {
            mode = Mode::ignored;
            if (h != "effect" && h != "midi" && h != "sample")
                warn ("Unknown header <" + h + ">");
        }
    }

    void opcode (const juce::String& name, const juce::String& value)
    {
        switch (mode)
        {
            case Mode::control: controlOpcode (name, value); break;
            case Mode::global: globalOps.add (name, value); break;
            case Mode::master: masterOps.add (name, value); break;
            case Mode::group: groupOps.add (name, value); break;
            case Mode::region: regionOps.add (name, value); break;
            case Mode::curve: curveOps.add (name, value); break;
            case Mode::none: globalOps.add (name, value); break; // opcodes before any header
            case Mode::ignored: break;
        }
    }

    void controlOpcode (const juce::String& name, const juce::String& value)
    {
        if (name == "default_path")
        {
            defaultPath = value.replaceCharacter ('\\', '/');
            if (defaultPath.isNotEmpty() && ! defaultPath.endsWithChar ('/'))
                defaultPath << "/";
        }
        else if (name.startsWith ("set_hdcc"))
        {
            const int cc = name.substring (8).getIntValue();
            if (cc >= 0 && cc < kNumCCs)
                result.ccDefaults[(size_t) cc] = juce::jlimit (0.0f, 1.0f, value.getFloatValue());
        }
        else if (name.startsWith ("set_cc"))
        {
            const int cc = name.substring (6).getIntValue();
            if (cc >= 0 && cc < kNumCCs)
                result.ccDefaults[(size_t) cc] = juce::jlimit (0.0f, 1.0f, value.getFloatValue() / 127.0f);
        }
        else if (name.startsWith ("label_cc"))
        {
            const int cc = name.substring (8).getIntValue();
            result.ccLabels[cc] = value;
        }
        else if (name == "note_offset" || name == "octave_offset" || name == "hint_ram_based")
        {
            if (value.getIntValue() != 0 && name != "hint_ram_based")
                warn ("Unsupported control opcode: " + name);
        }
        else
            noteUnknown (name);
    }

    void noteUnknown (const juce::String& name)
    {
        // strip trailing digits for a compact summary
        auto base = name.trimCharactersAtEnd ("0123456789");
        if (unknown.insert (base).second)
            result.unknownOpcodes.add (base);
    }

    void flushPending()
    {
        if (mode == Mode::region)
            buildRegion();
        else if (mode == Mode::curve)
            buildCurve();
        regionOps.clear();
        curveOps.clear();
    }

    void buildCurve()
    {
        int index = -1;
        std::map<int, float> pts;
        for (const auto& [n, v] : curveOps.ops)
        {
            if (n == "curve_index")
                index = v.getIntValue();
            else if (n.startsWithChar ('v') && n.substring (1).containsOnly ("0123456789"))
            {
                const int k = n.substring (1).getIntValue();
                if (k >= 0 && k <= 127)
                    pts[k] = v.getFloatValue();
            }
        }
        if (index >= 0)
            result.customCurves[index] = Curve::fromSparse (pts, 0.0f, 1.0f);
        else
            warn ("<curve> without curve_index");
    }

    // ---- regions -----------------------------------------------------------
    struct Pending
    {
        std::map<std::pair<int, int>, float> depth;
        std::map<std::pair<int, int>, int> curve;
        std::map<int, float> velPts;
        std::map<int, CcRange> cond, onCond;
        bool offTimeSet = false, offModeSet = false;
    };

    static bool parseIndexed (const juce::String& name, const char* prefix, int& index)
    {
        if (! name.startsWith (prefix))
            return false;
        const auto rest = name.substring ((int) strlen (prefix));
        if (rest.isEmpty() || ! rest.containsOnly ("0123456789"))
            return false;
        index = rest.getIntValue();
        return true;
    }

    bool modOpcode (Pending& p, const juce::String& name, const juce::String& value)
    {
        struct Alias { const char* prefix; Target t; bool isCurve; };
        static const Alias aliases[] = {
            { "amplitude_oncc", Target::amplitude, false }, { "amplitude_cc", Target::amplitude, false },
            { "amplitude_curvecc", Target::amplitude, true },
            { "volume_oncc", Target::volume, false }, { "gain_cc", Target::volume, false }, { "volume_cc", Target::volume, false },
            { "volume_curvecc", Target::volume, true },
            { "pan_oncc", Target::pan, false }, { "pan_cc", Target::pan, false }, { "pan_curvecc", Target::pan, true },
            { "tune_oncc", Target::tune, false }, { "tune_cc", Target::tune, false },
            { "pitch_oncc", Target::tune, false }, { "pitch_cc", Target::tune, false },
            { "tune_curvecc", Target::tune, true }, { "pitch_curvecc", Target::tune, true },
            { "offset_oncc", Target::offset, false }, { "offset_cc", Target::offset, false }, { "offset_curvecc", Target::offset, true },
            { "delay_oncc", Target::delay, false }, { "delay_cc", Target::delay, false }, { "delay_curvecc", Target::delay, true },
            { "cutoff_oncc", Target::cutoff, false }, { "cutoff_cc", Target::cutoff, false }, { "cutoff_curvecc", Target::cutoff, true },
        };
        // Longest prefixes must be tried first ("amplitude_curvecc" vs "amplitude_cc" differ in text, so order is safe).
        for (const auto& a : aliases)
        {
            int cc = 0;
            if (parseIndexed (name, a.prefix, cc))
            {
                if (cc < 0 || cc >= kNumCCs)
                    return true;
                const auto key = std::make_pair ((int) a.t, cc);
                if (a.isCurve)
                    p.curve[key] = value.getIntValue();
                else
                    p.depth[key] = value.getFloatValue();
                return true;
            }
        }
        return false;
    }

    void applyOpcode (Region& r, Pending& p, const juce::String& name, const juce::String& value)
    {
        int idx = 0;
        if (name == "sample")
        {
            const auto v = value.replaceCharacter ('\\', '/');
            if (v.startsWithChar ('*'))
            {
                r.silence = true;
                r.samplePath = {};
                if (v != "*silence")
                    warn ("Generator samples not supported (treated as silence): " + v);
            }
            else
            {
                r.silence = false;
                r.samplePath = rootDir.getChildFile (defaultPath + v).getFullPathName();
            }
        }
        else if (name == "key")
        {
            const int k = SfzParser::parseNoteName (value, -1);
            if (k >= 0)
                r.lokey = r.hikey = r.pitchKeycenter = k;
        }
        else if (name == "lokey") r.lokey = SfzParser::parseNoteName (value, r.lokey);
        else if (name == "hikey") r.hikey = SfzParser::parseNoteName (value, r.hikey);
        else if (name == "pitch_keycenter") r.pitchKeycenter = SfzParser::parseNoteName (value, r.pitchKeycenter);
        else if (name == "pitch_keytrack") r.pitchKeytrack = value.getFloatValue();
        else if (name == "lovel") r.lovel = value.getIntValue();
        else if (name == "hivel") r.hivel = value.getIntValue();
        else if (name == "tune" || name == "pitch") r.tune = value.getFloatValue();
        else if (name == "transpose") r.transpose = value.getIntValue();
        else if (name == "volume" || name == "gain") r.volume = value.getFloatValue();
        else if (name == "amplitude") r.amplitude = value.getFloatValue();
        else if (name == "pan") r.pan = value.getFloatValue();
        else if (name == "amp_veltrack") r.ampVeltrack = value.getFloatValue();
        else if (parseIndexed (name, "amp_velcurve_", idx))
        {
            if (idx >= 0 && idx <= 127)
                p.velPts[idx] = value.getFloatValue();
        }
        else if (name == "phase") r.phaseInvert = value.trim().equalsIgnoreCase ("invert");
        else if (name == "seq_length") r.seqLength = juce::jmax (1, value.getIntValue());
        else if (name == "seq_position") r.seqPosition = juce::jmax (1, value.getIntValue());
        else if (name == "lorand") r.lorand = value.getFloatValue();
        else if (name == "hirand") r.hirand = value.getFloatValue();
        else if (name == "trigger")
        {
            const auto v = value.trim().toLowerCase();
            r.trigger = (v == "release" || v == "release_key") ? Trigger::release : Trigger::attack;
        }
        else if (parseIndexed (name, "locc", idx))
            condition (p.cond, idx, value.getFloatValue(), true);
        else if (parseIndexed (name, "hicc", idx))
            condition (p.cond, idx, value.getFloatValue(), false);
        else if (parseIndexed (name, "lohdcc", idx))
            condition (p.cond, idx, value.getFloatValue() * 127.0f, true);
        else if (parseIndexed (name, "hihdcc", idx))
            condition (p.cond, idx, value.getFloatValue() * 127.0f, false);
        else if (parseIndexed (name, "on_locc", idx))
            condition (p.onCond, idx, value.getFloatValue(), true);
        else if (parseIndexed (name, "on_hicc", idx))
            condition (p.onCond, idx, value.getFloatValue(), false);
        else if (modOpcode (p, name, value)) {}
        else if (name == "ampeg_attack") r.ampegAttack = value.getFloatValue();
        else if (name == "ampeg_hold") r.ampegHold = value.getFloatValue();
        else if (name == "ampeg_decay") r.ampegDecay = value.getFloatValue();
        else if (name == "ampeg_sustain") r.ampegSustain = value.getFloatValue();
        else if (name == "ampeg_release") r.ampegRelease = value.getFloatValue();
        else if (name == "loop_mode" || name == "loopmode")
        {
            const auto v = value.trim().toLowerCase();
            r.loopModeSet = true;
            if (v == "one_shot") r.loopMode = LoopMode::oneShot;
            else if (v == "loop_continuous") r.loopMode = LoopMode::loopContinuous;
            else if (v == "loop_sustain") r.loopMode = LoopMode::loopSustain;
            else r.loopMode = LoopMode::noLoop;
        }
        else if (name == "loop_start" || name == "loopstart") r.loopStart = value.getLargeIntValue();
        else if (name == "loop_end" || name == "loopend") r.loopEnd = value.getLargeIntValue();
        else if (name == "offset") r.offset = value.getLargeIntValue();
        else if (name == "end") r.end = value.getLargeIntValue();
        else if (name == "delay") r.delay = value.getFloatValue();
        else if (name == "group") r.group = value.getIntValue();
        else if (name == "off_by") r.offBy = value.getIntValue();
        else if (name == "off_mode")
        {
            const auto v = value.trim().toLowerCase();
            p.offModeSet = true;
            r.offMode = v == "normal" ? OffMode::normal : (v == "time" ? OffMode::time : OffMode::fast);
        }
        else if (name == "off_time")
        {
            p.offTimeSet = true;
            r.offTime = value.getFloatValue();
        }
        else if (name == "off_shape") r.offShape = value.getFloatValue();
        else if (name == "polyphony") r.polyphony = value.getIntValue();
        else if (name == "note_polyphony") r.notePolyphony = value.getIntValue();
        else if (name == "fil_type" || name == "filtype")
        {
            const auto v = value.trim().toLowerCase();
            if (v == "lpf_1p") r.filType = FilterType::lpf1p;
            else if (v == "lpf_2p") r.filType = FilterType::lpf2p;
            else if (v == "hpf_1p") r.filType = FilterType::hpf1p;
            else if (v == "hpf_2p") r.filType = FilterType::hpf2p;
            else if (v == "bpf_2p") r.filType = FilterType::bpf2p;
            else
            {
                r.filType = FilterType::lpf2p;
                warn ("Filter type approximated as lpf_2p: " + v);
            }
        }
        else if (name == "cutoff") r.cutoff = value.getFloatValue();
        else if (name == "resonance") r.resonance = value.getFloatValue();
        else if (name == "group_label") r.groupLabel = value;
        else if (name == "region_label") r.regionLabel = value;
        else if (name == "master_label" || name == "global_label" || name.startsWith ("hint_")) {}
        else
            noteUnknown (name);
    }

    static void condition (std::map<int, CcRange>& m, int cc, float v, bool lo)
    {
        if (cc < 0 || cc >= kNumCCs)
            return;
        auto it = m.find (cc);
        if (it == m.end())
            it = m.emplace (cc, CcRange { cc, 0.0f, 127.0f }).first;
        if (lo)
            it->second.lo = v;
        else
            it->second.hi = v;
    }

    void buildRegion()
    {
        Region r;
        Pending p;
        r.scopeId = scopeCounter;

        for (auto* list : { &globalOps, &masterOps, &groupOps, &regionOps })
            for (const auto& [n, v] : list->ops)
                applyOpcode (r, p, n, v);

        if (r.samplePath.isEmpty() && ! r.silence)
        {
            warn ("Region without sample ignored");
            return;
        }

        if (p.offTimeSet && ! p.offModeSet)
            r.offMode = OffMode::time;

        if (! p.velPts.empty())
        {
            r.hasVelCurve = true;
            const auto c = Curve::fromSparse (p.velPts, 0.0f, 1.0f);
            r.velCurve = c.points;
        }

        for (const auto& [key, d] : p.depth)
        {
            CcMod m;
            m.cc = key.second;
            m.depth = d;
            auto ci = p.curve.find (key);
            m.curve = ci != p.curve.end() ? ci->second : 0;
            switch ((Target) key.first)
            {
                case Target::amplitude: r.amplitudeCc.push_back (m); break;
                case Target::volume: r.volumeCc.push_back (m); break;
                case Target::pan: r.panCc.push_back (m); break;
                case Target::tune: r.tuneCc.push_back (m); break;
                case Target::offset: r.offsetCc.push_back (m); break;
                case Target::delay: r.delayCc.push_back (m); break;
                case Target::cutoff: r.cutoffCc.push_back (m); break;
            }
        }

        for (const auto& [cc, range] : p.cond)
            r.conditions.push_back (range);

        if (! p.onCond.empty())
        {
            for (const auto& [cc, range] : p.onCond)
                r.onCc.push_back (range);
            r.trigger = Trigger::cc;
        }

        result.regions.push_back (std::move (r));
    }
};
} // namespace

int SfzParser::parseNoteName (const juce::String& value, int fallback)
{
    const auto v = value.trim().toLowerCase();
    if (v.isEmpty())
        return fallback;
    if (v.containsOnly ("-0123456789"))
        return juce::jlimit (-1, 127, v.getIntValue());

    static const int base[] = { 9, 11, 0, 2, 4, 5, 7 }; // a b c d e f g
    const auto letter = v[0];
    if (letter < 'a' || letter > 'g')
        return fallback;
    int note = base[letter - 'a'];
    int i = 1;
    if (i < v.length() && (v[i] == '#' || v[i] == 's'))
    {
        ++note;
        ++i;
    }
    else if (i < v.length() && v[i] == 'b')
    {
        --note;
        ++i;
    }
    const int octave = v.substring (i).getIntValue();
    return juce::jlimit (0, 127, note + (octave + 1) * 12);
}

ParsedSfz SfzParser::parseFile (const juce::File& file)
{
    ParsedSfz result;
    result.sourceFile = file;
    Builder b (result, file);
    b.processFile (file, 0);
    b.finish();
    return result;
}

ParsedSfz SfzParser::parseString (const juce::String& text, const juce::File& virtualFile)
{
    ParsedSfz result;
    result.sourceFile = virtualFile;
    Builder b (result, virtualFile);
    b.processText (text, virtualFile, 0);
    b.finish();
    return result;
}

} // namespace dkd
