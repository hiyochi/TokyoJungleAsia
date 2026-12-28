/*
 * tj_trp.h — minimal reader for PlayStation 3 trophy packs (TROPHY.TRP).
 *
 * Retail PS3 trophy packs start with segment-table magic dc a2 4d 00, followed at
 * offset 0x40 by 64-byte entries: char name[36], u32be data_offset (+36),
 * u32 flags (+40), u32be data_size (+44), then 12 reserved bytes. The .SFM payloads
 * in this game's pack are plain UTF-8 XML (trophyconf with <trophy id="..." hidden="..."
 * ttype="..."> children holding <name> and <detail>). TROPCONF.SFM carries the trophy
 * IDs/grades; TROP.SFM is default English and TROP_NN.SFM (NN = Sony language code:
 * 00 ja, 01 en, 09 ko, 10 zh-Hant, ...) carries localized strings.
 *
 * Header-only and dependency-free so tests can compile it directly.
 */
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace tj_trp {

struct Trophy {
    uint32_t id = 0;
    char grade = 'B';       /* 'P' platinum, 'G' gold, 'S' silver, 'B' bronze */
    bool hidden = false;
    std::string name;
    std::string detail;
};

inline uint32_t read_be32(const uint8_t* p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

inline void append_utf8(std::string& out, uint32_t cp) {
    if (cp <= 0x7F) {
        out.push_back(char(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(char(0xC0 | (cp >> 6)));
        out.push_back(char(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(char(0xE0 | (cp >> 12)));
        out.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(char(0x80 | (cp & 0x3F)));
    } else if (cp <= 0x10FFFF) {
        out.push_back(char(0xF0 | (cp >> 18)));
        out.push_back(char(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(char(0x80 | (cp & 0x3F)));
    }
}

inline std::string decode_text(std::string_view in) {
    std::string raw;
    raw.reserve(in.size());
    for (size_t i = 0; i < in.size();) {
        if (in[i] != '&') {
            raw.push_back(in[i++]);
            continue;
        }
        const size_t semi = in.find(';', i + 1);
        if (semi == std::string_view::npos || semi - i > 10) {
            raw.push_back(in[i++]);
            continue;
        }
        const std::string_view ent = in.substr(i + 1, semi - i - 1);
        if (ent == "amp") { raw.push_back('&'); i = semi + 1; continue; }
        if (ent == "lt") { raw.push_back('<'); i = semi + 1; continue; }
        if (ent == "gt") { raw.push_back('>'); i = semi + 1; continue; }
        if (ent == "quot") { raw.push_back('"'); i = semi + 1; continue; }
        if (ent == "apos") { raw.push_back('\''); i = semi + 1; continue; }
        if (!ent.empty() && ent[0] == '#') {
            uint32_t cp = 0;
            if (ent.size() > 2 && (ent[1] == 'x' || ent[1] == 'X'))
                cp = (uint32_t)strtoul(std::string(ent.substr(2)).c_str(), nullptr, 16);
            else
                cp = (uint32_t)strtoul(std::string(ent.substr(1)).c_str(), nullptr, 10);
            if (cp > 0 && cp <= 0x10FFFF) append_utf8(raw, cp);
            i = semi + 1;
            continue;
        }
        raw.push_back(in[i++]);
    }
    /* Collapse whitespace/newlines into single spaces and trim ends. */
    std::string clean;
    clean.reserve(raw.size());
    bool space = true;
    for (unsigned char c : raw) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            if (!space) { clean.push_back(' '); space = true; }
        } else {
            clean.push_back(char(c));
            space = false;
        }
    }
    while (!clean.empty() && clean.back() == ' ') clean.pop_back();
    return clean;
}

/* Parse attributes inside one XML start tag, matching key boundaries so "id" never hits "pid". */
inline std::string tag_attr(std::string_view tag, const char* key) {
    std::string pat = " ";
    pat += key;
    pat += "=\"";
    const size_t at = tag.find(pat);
    if (at == std::string_view::npos) return {};
    const size_t start = at + pat.size();
    const size_t end = tag.find('"', start);
    if (end == std::string_view::npos) return {};
    return std::string(tag.substr(start, end - start));
}

inline std::string inner_tag(std::string_view body, const char* tag_name) {
    std::string open = "<";
    open += tag_name;
    open += ">";
    const size_t a = body.find(open);
    if (a == std::string_view::npos) return {};
    std::string close = "</";
    close += tag_name;
    close += ">";
    const size_t b = body.find(close, a + open.size());
    if (b == std::string_view::npos) return {};
    return decode_text(body.substr(a + open.size(), b - (a + open.size())));
}

/* Parse <trophy ...> entries of an SFM XML text. */
inline bool parse_sfm(std::string_view xml,
                      std::vector<std::pair<uint32_t, std::pair<char, bool>>>& meta,
                      std::map<uint32_t, std::pair<std::string, std::string>>& texts) {
    size_t pos = 0;
    while (true) {
        const size_t at = xml.find("<trophy", pos);
        if (at == std::string_view::npos) break;
        const char after = at + 7 < xml.size() ? xml[at + 7] : '\0';
        if (after != ' ' && after != '>' && after != '/' && after != '\t') {
            pos = at + 7;   /* e.g. <trophyconf> */
            continue;
        }
        const size_t gt = xml.find('>', at + 7);
        if (gt == std::string_view::npos) break;
        const std::string_view tag = xml.substr(at, gt - at + 1);
        const std::string id_s = tag_attr(tag, "id");
        if (id_s.empty()) { pos = gt + 1; continue; }
        const long id_l = strtol(id_s.c_str(), nullptr, 10);
        if (id_l < 0 || id_l > 65535) { pos = gt + 1; continue; }
        const uint32_t id = (uint32_t)id_l;
        std::string grade_s = tag_attr(tag, "ttype");
        char grade = grade_s.empty() ? 'B' : grade_s[0];
        if (grade != 'P' && grade != 'G' && grade != 'S' && grade != 'B') grade = 'B';
        const bool hidden = tag_attr(tag, "hidden") == "yes";

        std::string name, detail;
        bool self_closing = !tag.empty() && tag[tag.size() - 2] == '/';
        size_t next = gt + 1;
        if (!self_closing) {
            const size_t close = xml.find("</trophy>", gt + 1);
            if (close != std::string_view::npos) {
                const std::string_view body = xml.substr(gt + 1, close - (gt + 1));
                name = inner_tag(body, "name");
                detail = inner_tag(body, "detail");
                next = close + 9;
            }
        }
        meta.emplace_back(id, std::make_pair(grade, hidden));
        if (!name.empty() || !detail.empty()) texts[id] = std::make_pair(name, detail);
        pos = next;
    }
    return !meta.empty() || !texts.empty();
}

/* Extract <title-name> / <title-detail> from an SFM XML segment (empty when absent). */
inline void parse_sfm_set_title(std::string_view xml, std::string& title_name, std::string& title_detail) {
    const size_t tn_a = xml.find("<title-name>");
    if (tn_a != std::string_view::npos) {
        const size_t tn_b = xml.find("</title-name>", tn_a);
        if (tn_b != std::string_view::npos) title_name = decode_text(xml.substr(tn_a + 12, tn_b - (tn_a + 12)));
    }
    const size_t td_a = xml.find("<title-detail>");
    if (td_a != std::string_view::npos) {
        const size_t td_b = xml.find("</title-detail>", td_a);
        if (td_b != std::string_view::npos) title_detail = decode_text(xml.substr(td_a + 14, td_b - (td_a + 14)));
    }
}

/* Parse TRP segment table and collect SFM XML payloads (views into data). */
inline bool parse_sfm_segments(const uint8_t* data, size_t size,
                               std::map<std::string, std::string_view>& out) {
    if (!data || size < 0x40) return false;
    if (!(data[0] == 0xDC && data[1] == 0xA2 && data[2] == 0x4D && data[3] == 0x00))
        return false;
    for (size_t off = 0x40; off + 64 <= size && off < 0x40 + 1024 * 64; off += 64) {
        std::string name;
        bool valid_name = true;
        for (int i = 0; i < 36; i++) {
            const unsigned char c = data[off + i];
            if (c == 0) break;
            if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                  (c >= '0' && c <= '9') || c == '_' || c == '.')) {
                valid_name = false;
                break;
            }
            name.push_back(char(c));
        }
        if (name.empty() || !valid_name) break;   /* end of table / padding */
        const uint32_t data_off = read_be32(data + off + 36);
        const uint32_t data_size = read_be32(data + off + 44);
        if (data_off > size || data_size > size - data_off) {
            if (data_off >= size) break;
            continue;
        }
        if (name.size() >= 4 && name.compare(name.size() - 4, 4, ".SFM") == 0 && data_size > 0) {
            std::string_view sv((const char*)data + data_off, data_size);
            if (sv.find('<') != std::string_view::npos) out[name] = sv;
        }
    }
    return !out.empty();
}

/* Load the ordered trophy list with strings for lang_code (Sony language index). */
inline bool load_trophies_ex(const uint8_t* data, size_t size, int lang_code,
                             std::vector<Trophy>& out,
                             std::string* set_title = nullptr, std::string* set_detail = nullptr) {
    out.clear();
    if (set_title) set_title->clear();
    if (set_detail) set_detail->clear();
    std::map<std::string, std::string_view> segs;
    if (!parse_sfm_segments(data, size, segs)) return false;

    std::vector<std::pair<uint32_t, std::pair<char, bool>>> conf_meta;
    std::map<uint32_t, std::pair<std::string, std::string>> conf_texts;
    auto it_conf = segs.find("TROPCONF.SFM");
    if (it_conf != segs.end()) parse_sfm(it_conf->second, conf_meta, conf_texts);

    std::vector<std::pair<uint32_t, std::pair<char, bool>>> en_meta;
    std::map<uint32_t, std::pair<std::string, std::string>> en_texts;
    auto it_en = segs.find("TROP.SFM");
    if (it_en != segs.end()) parse_sfm(it_en->second, en_meta, en_texts);
    if (conf_meta.empty()) {
        conf_meta = en_meta;
    }
    if (conf_meta.empty()) return false;

    char key[16];
    snprintf(key, sizeof key, "TROP_%02d.SFM", lang_code >= 0 && lang_code <= 99 ? lang_code : 1);
    std::map<uint32_t, std::pair<std::string, std::string>> loc_texts;
    std::vector<std::pair<uint32_t, std::pair<char, bool>>> loc_meta;
    auto it_loc = segs.find(key);
    if (it_loc != segs.end()) parse_sfm(it_loc->second, loc_meta, loc_texts);
    /* TROP_01 is also English when lang_code = 1; TROP.SFM covers fallbacks. */
    std::string st, sd, ent, end;
    if (it_en != segs.end()) parse_sfm_set_title(it_en->second, st, sd);
    if (it_loc != segs.end()) parse_sfm_set_title(it_loc->second, ent, end);
    if (!ent.empty()) st = ent;
    if (!end.empty()) sd = end;
    if (set_title) *set_title = st;
    if (set_detail) *set_detail = sd;

    for (const auto& m : conf_meta) {
        Trophy t;
        t.id = m.first;
        t.grade = m.second.first;
        t.hidden = m.second.second;
        auto li = loc_texts.find(t.id);
        if (li != loc_texts.end()) { t.name = li->second.first; t.detail = li->second.second; }
        if (t.name.empty()) {
            auto ei = en_texts.find(t.id);
            if (ei != en_texts.end()) {
                if (t.name.empty()) t.name = ei->second.first;
                if (t.detail.empty()) t.detail = ei->second.second;
            }
        }
        out.push_back(std::move(t));
    }
    return !out.empty();
}

inline bool load_trophies(const uint8_t* data, size_t size, int lang_code,
                          std::vector<Trophy>& out) {
    return load_trophies_ex(data, size, lang_code, out, nullptr, nullptr);
}

/* PS3 native list mapping: trophy grade -> native_list gamerscore argument chosen so
 * RecompLauncher's gamerscore_points() (1..10->5, 11..25->10, 26..50->25, >50->50) lands on
 * the intended Recomp Achievements point value (B=5, S=10, G=25). Platinum returns 0. */
inline uint32_t gamerscore_for_grade(char grade) {
    switch (grade) {
        case 'G': return 40;    /* -> 25 points */
        case 'S': return 15;    /* -> 10 points */
        case 'P': return 0;     /* excluded from PS3 native lists per SPEC */
        default:  return 5;     /* 'B' -> 5 points */
    }
}

} // namespace tj_trp
