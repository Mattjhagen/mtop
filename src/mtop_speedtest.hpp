// [AI generated] Read-only recent speedtest panel for the mtop fork.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

namespace MtopSpeedtest {
    inline int height = 0;
    inline int x = 0, y = 0, width = 0;
    inline int scroll_offset = 0;

    struct Sample {
        string timestamp;
        double download_mbps = 0;
        double upload_mbps = 0;
        double ping_ms = 0;
    };

    inline std::vector<Sample> samples;
    inline std::chrono::steady_clock::time_point sampled{};

    inline bool scalar(const string& line, const string& key, string& value) {
        const string needle = "\"" + key + "\"";
        auto pos = line.find(needle);
        if (pos == string::npos) return false;
        pos = line.find(':', pos + needle.size());
        if (pos == string::npos) return false;
        ++pos;
        while (pos < line.size() && (line[pos] == ' ' || line[pos] == '\t')) ++pos;
        if (pos == line.size()) return false;
        value.clear();
        if (line[pos] == '"') {
            ++pos;
            while (pos < line.size() && line[pos] != '"') {
                if (line[pos] == '\\' && pos + 1 < line.size()) ++pos;
                value += line[pos++];
            }
            return pos < line.size();
        }
        const auto end = line.find_first_of(",} \t\r\n", pos);
        value = line.substr(pos, end == string::npos ? string::npos : end - pos);
        return !value.empty() && value != "null";
    }

    inline bool number(const string& line, const string& key, double& result) {
        string raw;
        if (!scalar(line, key, raw)) return false;
        char* end = nullptr;
        result = std::strtod(raw.c_str(), &end);
        return end != raw.c_str() && *end == '\0' && std::isfinite(result);
    }

    inline bool parse_json_line(const string& line, Sample& sample) {
        string stamp;
        if (!scalar(line, "recorded_at", stamp) && !scalar(line, "timestamp", stamp)) return false;
        double download = 0, upload = 0, ping = -1;
        if (!number(line, "download", download) || !number(line, "upload", upload)) return false;
        if (!number(line, "ping", ping) || ping > 10'000) ping = -1;
        if (download < 0 || upload < 0 || ping < -1) return false;
        sample = {stamp, download / 1'000'000.0, upload / 1'000'000.0, ping};
        return true;
    }

    inline std::vector<string> tail_lines(const string& path, size_t count) {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file) return {};
        auto position = static_cast<std::streamoff>(file.tellg());
        std::vector<string> reversed;
        string line;
        while (position > 0 && reversed.size() < count) {
            file.seekg(--position);
            char c = 0;
            if (!file.get(c)) break;
            if (c == '\n') {
                if (!line.empty()) {
                    std::reverse(line.begin(), line.end());
                    reversed.push_back(std::move(line));
                    line.clear();
                }
            } else if (c != '\r') {
                line += c;
            }
        }
        if (!line.empty() && reversed.size() < count) {
            std::reverse(line.begin(), line.end());
            reversed.push_back(std::move(line));
        }
        std::reverse(reversed.begin(), reversed.end());
        return reversed;
    }

    inline void poll() {
        const auto now = std::chrono::steady_clock::now();
        if (now - sampled < std::chrono::seconds(15)) return;
        sampled = now;
        const char* configured = std::getenv("MTOP_SPEEDTEST_FILE");
        const string path = configured && *configured
            ? configured : "/home/matt/R510-Speedtest-Results/results.jsonl";
        samples.clear();
        for (const auto& line : tail_lines(path, 30)) {
            Sample sample;
            if (parse_json_line(line, sample)) samples.push_back(std::move(sample));
        }
    }

    inline string format(double value, int precision) {
        char buffer[32];
        std::snprintf(buffer, sizeof(buffer), "%.*f", precision, value);
        return buffer;
    }

    inline string local_time(const string& timestamp) {
        int year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0;
        if (std::sscanf(timestamp.c_str(), "%d-%d-%dT%d:%d:%d",
                        &year, &month, &day, &hour, &minute, &second) < 5) return "--:--";
        std::tm utc{};
        utc.tm_year = year - 1900;
        utc.tm_mon = month - 1;
        utc.tm_mday = day;
        utc.tm_hour = hour;
        utc.tm_min = minute;
        utc.tm_sec = second;
        const std::time_t epoch = timegm(&utc);
        std::tm local{};
        if (!localtime_r(&epoch, &local)) return "--:--";
        char buffer[6];
        if (std::strftime(buffer, sizeof(buffer), "%H:%M", &local) == 0) return "--:--";
        return buffer;
    }

    inline bool contains(int col, int row) {
        return col >= x && col < x + width && row >= y && row < y + height;
    }

    inline void scroll(int delta) {
        scroll_offset = std::max(0, scroll_offset + delta);
    }

    inline const char* download_color(double mbps) {
        if (mbps >= 75.0) return "cpu_start";       // green
        if (mbps >= 50.0) return "cpu_mid";         // light yellow
        if (mbps >= 25.0) return "available_start"; // orange
        return "cpu_end";                           // red
    }

    inline const char* upload_color(double mbps) {
        if (mbps >= 20.0) return "cpu_start";        // green
        if (mbps >= 10.0) return "available_start"; // orange
        if (mbps >= 5.0) return "cpu_mid";          // light yellow
        return "cpu_end";                            // red
    }

    inline string draw(int x, int y, int width) {
        if (!height) return "";
        MtopSpeedtest::x = x;
        MtopSpeedtest::y = y;
        MtopSpeedtest::width = width;
        poll();
        string out = Draw::createBox(x, y, width, height, Theme::c("proc_box"), true,
                                     "speedtest (wheel down = older)", "", 0);
        int row = y + 1;
        auto line = [&](const string& text, const string& color = "main_fg") {
            if (row >= y + height - 1) return;
            string clipped = text;
            if (static_cast<int>(clipped.size()) > width - 4) clipped.resize(width - 4);
            out += Mv::to(row++, x + 2) + Theme::c(color) + clipped;
        };
        if (samples.empty()) {
            line("Waiting for first result", "inactive_fg");
            return out + Fx::reset;
        }
        const int visible_rows = std::max(0, height - 2);
        const int max_offset = std::max(0, static_cast<int>(samples.size()) - visible_rows);
        scroll_offset = std::clamp(scroll_offset, 0, max_offset);
        for (int offset = scroll_offset;
             offset < static_cast<int>(samples.size()) && row < y + height - 1; ++offset) {
            const auto& item = samples[samples.size() - 1 - offset];
            const string time = local_time(item.timestamp);
            const string download = format(item.download_mbps, 1);
            const string upload = format(item.upload_mbps, 1);
            const string ping = item.ping_ms >= 0 ? format(item.ping_ms, 1) + " ms" : "-- ms";
            std::vector<std::pair<string, string>> parts = {
                {time + "  ", "main_fg"},
                {download, download_color(item.download_mbps)},
                {"/", "main_fg"},
                {upload, upload_color(item.upload_mbps)},
                {"  " + ping, "main_fg"}
            };
            int remaining = std::max(0, width - 5);
            out += Mv::to(row++, x + 2);
            for (auto& [text, color] : parts) {
                if (remaining <= 0) break;
                if (static_cast<int>(text.size()) > remaining) text.resize(remaining);
                out += Theme::c(color) + text + Theme::c("main_fg");
                remaining -= static_cast<int>(text.size());
            }
        }

        if (static_cast<int>(samples.size()) > visible_rows && visible_rows > 0) {
            const int track_top = y + 2;
            const int track_bottom = y + height - 3;
            const int track_size = std::max(1, track_bottom - track_top + 1);
            const int thumb_size = std::clamp(
                track_size * visible_rows / static_cast<int>(samples.size()), 1, track_size);
            const int travel = track_size - thumb_size;
            const int thumb_start = track_top + (max_offset > 0
                ? static_cast<int>(std::lround(static_cast<double>(scroll_offset) * travel / max_offset))
                : 0);
            out += Theme::c("main_fg") + Fx::b
                + Mv::to(y + 1, x + width - 2) + Symbols::up
                + Mv::to(y + height - 2, x + width - 2) + Symbols::down;
            for (int track = 0; track < track_size; ++track) {
                const int screen_row = track_top + track;
                const bool thumb = screen_row >= thumb_start && screen_row < thumb_start + thumb_size;
                out += Mv::to(screen_row, x + width - 2)
                    + (thumb ? Theme::c("main_fg") + "█" : Theme::c("inactive_fg") + " ");
            }
        }
        return out + Fx::reset;
    }
}
