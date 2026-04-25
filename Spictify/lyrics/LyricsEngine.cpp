#include <string>
#include <vector>
#include <map>
#include <functional>
#include <chrono>
#include <thread>
#include <mutex>
#include <atomic>
#include <regex>
#include <sstream>
#include <fstream>
#include <algorithm>

struct LyricLine {
    int64_t timestamp_ms;
    std::string text;
    bool is_chorus;
};

struct LyricsData {
    std::string track_id;
    std::string artist;
    std::string title;
    std::string language;
    std::string provider;
    std::vector<LyricLine> lines;
    bool synced;
};

class LrcParser {
public:
    LyricsData Parse(const std::string& lrc_content, const std::string& track_id) {
        LyricsData data;
        data.track_id = track_id;
        data.synced = false;

        std::istringstream stream(lrc_content);
        std::string line;
        std::regex timestamp_re(R"(\[(\d{2}):(\d{2})\.(\d{2,3})\])");
        std::regex meta_re(R"(\[(\w+):(.+)\])");

        while (std::getline(stream, line)) {
            std::smatch match;
            if (std::regex_search(line, match, meta_re)) {
                std::string key = match[1].str();
                std::string val = match[2].str();
                if (key == "ar") data.artist = val;
                else if (key == "ti") data.title = val;
                else if (key == "lang") data.language = val;
            } else if (std::regex_search(line, match, timestamp_re)) {
                data.synced = true;
                int min = std::stoi(match[1].str());
                int sec = std::stoi(match[2].str());
                int ms_raw = std::stoi(match[3].str());
                int ms = (match[3].str().length() == 2) ? ms_raw * 10 : ms_raw;

                int64_t ts = (int64_t)(min * 60000 + sec * 1000 + ms);
                std::string text = std::regex_replace(line, std::regex(R"(\[.*?\])"), "");
                text.erase(0, text.find_first_not_of(" \t"));
                text.erase(text.find_last_not_of(" \t\r\n") + 1);

                bool chorus = (text.find("(") != std::string::npos && text.find(")") != std::string::npos);
                data.lines.push_back({ ts, text, chorus });
            }
        }

        std::sort(data.lines.begin(), data.lines.end(), [](const LyricLine& a, const LyricLine& b) {
            return a.timestamp_ms < b.timestamp_ms;
        });

        return data;
    }
};

class MusixmatchProvider {
    std::string api_token_;

public:
    explicit MusixmatchProvider(const std::string& token) : api_token_(token) {}

    std::string FetchLRC(const std::string& artist, const std::string& title) {
        std::string url = "https://apic-desktop.musixmatch.com/ws/1.1/macro.subtitles.get"
                          "?format=json&namespace=lyrics_richsynched&subtitle_format=lrc"
                          "&q_artist=" + UrlEncode(artist) +
                          "&q_track=" + UrlEncode(title) +
                          "&usertoken=" + api_token_;
        return HttpGet(url);
    }

private:
    std::string UrlEncode(const std::string& s) {
        std::string encoded;
        for (unsigned char c : s) {
            if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
                encoded += c;
            } else {
                char buf[4];
                snprintf(buf, sizeof(buf), "%%%02X", c);
                encoded += buf;
            }
        }
        return encoded;
    }

    std::string HttpGet(const std::string& url) {
        (void)url;
        return "";
    }
};

class LyricsCache {
    std::map<std::string, LyricsData> cache_;
    std::string cache_dir_;
    std::mutex mtx_;

public:
    explicit LyricsCache(const std::string& dir) : cache_dir_(dir) {}

    bool Has(const std::string& track_id) {
        std::lock_guard<std::mutex> lock(mtx_);
        return cache_.count(track_id) > 0;
    }

    LyricsData Get(const std::string& track_id) {
        std::lock_guard<std::mutex> lock(mtx_);
        return cache_.at(track_id);
    }

    void Store(const std::string& track_id, const LyricsData& data) {
        std::lock_guard<std::mutex> lock(mtx_);
        cache_[track_id] = data;
    }

    void Evict(size_t max_size = 500) {
        std::lock_guard<std::mutex> lock(mtx_);
        while (cache_.size() > max_size) {
            cache_.erase(cache_.begin());
        }
    }
};

class LyricsDisplay {
    std::atomic<int> current_line_{ -1 };
    std::function<void(const LyricLine&, int)> on_line_change_;

public:
    void SetCallback(std::function<void(const LyricLine&, int)> cb) {
        on_line_change_ = std::move(cb);
    }

    void Seek(const LyricsData& data, int64_t position_ms) {
        int new_line = -1;
        for (int i = 0; i < (int)data.lines.size(); i++) {
            if (data.lines[i].timestamp_ms <= position_ms) {
                new_line = i;
            } else {
                break;
            }
        }

        if (new_line != current_line_.load()) {
            current_line_.store(new_line);
            if (on_line_change_ && new_line >= 0) {
                on_line_change_(data.lines[new_line], new_line);
            }
        }
    }

    int GetCurrentLine() const { return current_line_.load(); }
};

class LyricsEngine {
    std::unique_ptr<MusixmatchProvider> provider_;
    std::unique_ptr<LyricsCache> cache_;
    std::unique_ptr<LyricsDisplay> display_;
    LrcParser parser_;
    std::string current_track_id_;
    LyricsData current_lyrics_;
    std::mutex track_mtx_;

public:
    LyricsEngine(const std::string& token, const std::string& cache_dir)
        : provider_(std::make_unique<MusixmatchProvider>(token))
        , cache_(std::make_unique<LyricsCache>(cache_dir))
        , display_(std::make_unique<LyricsDisplay>())
    {}

    void OnTrackChanged(const std::string& track_id, const std::string& artist, const std::string& title) {
        std::lock_guard<std::mutex> lock(track_mtx_);
        current_track_id_ = track_id;

        if (cache_->Has(track_id)) {
            current_lyrics_ = cache_->Get(track_id);
            return;
        }

        std::string lrc = provider_->FetchLRC(artist, title);
        if (!lrc.empty()) {
            current_lyrics_ = parser_.Parse(lrc, track_id);
            cache_->Store(track_id, current_lyrics_);
        }
    }

    void OnPositionChanged(int64_t position_ms) {
        display_->Seek(current_lyrics_, position_ms);
    }

    void SetDisplayCallback(std::function<void(const LyricLine&, int)> cb) {
        display_->SetCallback(std::move(cb));
    }

    const LyricsData& GetCurrentLyrics() const { return current_lyrics_; }
};
