#include "emotion/storage.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <map>
#include <sstream>
#include <stdexcept>

#include "emotion/logger.hpp"

#if EMOTION_WITH_SQLITE
#  include <sqlite3.h>
#endif

namespace emotion {

namespace {

void ensure_parent_dir(const std::string& path) {
    std::filesystem::path p(path);
    if (p.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(p.parent_path(), ec);
    }
}

std::string fmt_double(double v) {
    std::ostringstream oss;
    oss << std::setprecision(10) << v;
    return oss.str();
}

// CSV 简易解析: 假设字段中不含逗号或引号 (我们自己写的, 可控)
std::vector<std::string> split_csv_line(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == ',') { out.push_back(cur); cur.clear(); }
        else if (c == '\r') { continue; }
        else cur.push_back(c);
    }
    out.push_back(cur);
    return out;
}

} // namespace

// ===================================================================
// CSV backend
// ===================================================================

class CsvStorage : public IStorage {
public:
    CsvStorage(std::string ind_path, std::string sent_path)
        : ind_path_(std::move(ind_path)),
          sent_path_(std::move(sent_path)) {}

    void init() override {
        ensure_parent_dir(ind_path_);
        ensure_parent_dir(sent_path_);
        load_indicators();
        load_sentiment();
    }

    void upsert_indicators(const DailyIndicators& row) override {
        indicators_by_date_[row.date] = row;
        flush_indicators();
    }

    void upsert_sentiment(const SentimentRow& row) override {
        sentiment_by_date_[row.date] = row;
        flush_sentiment();
    }

    std::vector<DailyIndicators> load_recent_indicators(int limit) override {
        std::vector<DailyIndicators> out;
        out.reserve(indicators_by_date_.size());
        for (auto& kv : indicators_by_date_) out.push_back(kv.second);
        if (limit > 0 && static_cast<int>(out.size()) > limit) {
            out.erase(out.begin(), out.end() - limit);
        }
        return out;
    }

    std::optional<SentimentRow> get_sentiment(const std::string& d) override {
        auto it = sentiment_by_date_.find(d);
        if (it == sentiment_by_date_.end()) return std::nullopt;
        return it->second;
    }

private:
    void load_indicators() {
        indicators_by_date_.clear();
        std::ifstream ifs(ind_path_);
        if (!ifs) return;
        std::string line;
        bool header = true;
        while (std::getline(ifs, line)) {
            if (line.empty()) continue;
            if (header) { header = false; continue; }
            auto cols = split_csv_line(line);
            if (cols.size() < 9) continue;
            try {
                DailyIndicators d{};
                d.date              = cols[0];
                d.n_up              = std::stoll(cols[1]);
                d.n_down            = std::stoll(cols[2]);
                d.n_flat            = std::stoll(cols[3]);
                d.adl               = std::stoll(cols[4]);
                d.total_turnover    = std::stod(cols[5]);
                d.total_float_cap   = std::stod(cols[6]);
                d.turnover_rate     = std::stod(cols[7]);
                d.mean_discount     = std::stod(cols[8]);
                d.discount_valid    = (cols.size() > 9) ? (cols[9] == "1") : false;
                indicators_by_date_[d.date] = d;
            } catch (const std::exception& e) {
                LOG_WARN("CSV indicators 行解析失败: " << e.what() << " line=" << line);
            }
        }
        LOG_DEBUG("loaded " << indicators_by_date_.size() << " indicator rows from " << ind_path_);
    }

    void load_sentiment() {
        sentiment_by_date_.clear();
        std::ifstream ifs(sent_path_);
        if (!ifs) return;
        std::string line;
        bool header = true;
        while (std::getline(ifs, line)) {
            if (line.empty()) continue;
            if (header) { header = false; continue; }
            auto cols = split_csv_line(line);
            if (cols.size() < 4) continue;
            try {
                SentimentRow s{};
                s.date     = cols[0];
                s.is_total = std::stod(cols[1]);
                s.hfs      = std::stod(cols[2]);
                s.lfs      = std::stod(cols[3]);
                sentiment_by_date_[s.date] = s;
            } catch (const std::exception& e) {
                LOG_WARN("CSV sentiment 行解析失败: " << e.what());
            }
        }
        LOG_DEBUG("loaded " << sentiment_by_date_.size() << " sentiment rows from " << sent_path_);
    }

    void flush_indicators() {
        std::ofstream ofs(ind_path_, std::ios::trunc);
        if (!ofs) throw std::runtime_error("无法写入文件: " + ind_path_);
        ofs << "date,n_up,n_down,n_flat,adl,total_turnover,total_float_cap,"
               "turnover_rate,mean_discount,discount_valid\n";
        for (auto& kv : indicators_by_date_) {
            const auto& d = kv.second;
            ofs << d.date << ',' << d.n_up << ',' << d.n_down << ','
                << d.n_flat << ',' << d.adl << ',' << fmt_double(d.total_turnover) << ','
                << fmt_double(d.total_float_cap) << ',' << fmt_double(d.turnover_rate) << ','
                << fmt_double(d.mean_discount) << ',' << (d.discount_valid ? 1 : 0) << '\n';
        }
    }

    void flush_sentiment() {
        std::ofstream ofs(sent_path_, std::ios::trunc);
        if (!ofs) throw std::runtime_error("无法写入文件: " + sent_path_);
        ofs << "date,IS_total,HFS,LFS\n";
        for (auto& kv : sentiment_by_date_) {
            const auto& s = kv.second;
            ofs << s.date << ',' << fmt_double(s.is_total) << ','
                << fmt_double(s.hfs) << ',' << fmt_double(s.lfs) << '\n';
        }
    }

    std::string ind_path_;
    std::string sent_path_;
    std::map<std::string, DailyIndicators> indicators_by_date_; // 按日期升序
    std::map<std::string, SentimentRow>    sentiment_by_date_;
};

std::unique_ptr<IStorage>
make_csv_storage(const std::string& history_csv,
                 const std::string& sentiment_csv) {
    return std::make_unique<CsvStorage>(history_csv, sentiment_csv);
}

// ===================================================================
// SQLite backend
// ===================================================================

#if EMOTION_WITH_SQLITE

class SqliteStorage : public IStorage {
public:
    explicit SqliteStorage(std::string path) : path_(std::move(path)) {}

    ~SqliteStorage() override {
        if (db_) sqlite3_close(db_);
    }

    void init() override {
        ensure_parent_dir(path_);
        if (sqlite3_open(path_.c_str(), &db_) != SQLITE_OK) {
            std::string e = sqlite3_errmsg(db_);
            sqlite3_close(db_); db_ = nullptr;
            throw std::runtime_error("sqlite3_open 失败: " + e);
        }
        exec_or_throw(
            "CREATE TABLE IF NOT EXISTS daily_indicators ("
            " date TEXT PRIMARY KEY,"
            " n_up INTEGER, n_down INTEGER, n_flat INTEGER, adl INTEGER,"
            " total_turnover REAL, total_float_cap REAL,"
            " turnover_rate REAL, mean_discount REAL, discount_valid INTEGER"
            ");");
        exec_or_throw(
            "CREATE TABLE IF NOT EXISTS sentiment ("
            " date TEXT PRIMARY KEY,"
            " is_total REAL, hfs REAL, lfs REAL"
            ");");
    }

    void upsert_indicators(const DailyIndicators& r) override {
        const char* sql =
            "INSERT INTO daily_indicators(date,n_up,n_down,n_flat,adl,"
            " total_turnover,total_float_cap,turnover_rate,mean_discount,discount_valid)"
            " VALUES(?,?,?,?,?,?,?,?,?,?)"
            " ON CONFLICT(date) DO UPDATE SET"
            " n_up=excluded.n_up, n_down=excluded.n_down, n_flat=excluded.n_flat,"
            " adl=excluded.adl, total_turnover=excluded.total_turnover,"
            " total_float_cap=excluded.total_float_cap, turnover_rate=excluded.turnover_rate,"
            " mean_discount=excluded.mean_discount, discount_valid=excluded.discount_valid;";
        sqlite3_stmt* st = nullptr;
        prepare(sql, &st);
        sqlite3_bind_text  (st, 1, r.date.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64 (st, 2, r.n_up);
        sqlite3_bind_int64 (st, 3, r.n_down);
        sqlite3_bind_int64 (st, 4, r.n_flat);
        sqlite3_bind_int64 (st, 5, r.adl);
        sqlite3_bind_double(st, 6, r.total_turnover);
        sqlite3_bind_double(st, 7, r.total_float_cap);
        sqlite3_bind_double(st, 8, r.turnover_rate);
        sqlite3_bind_double(st, 9, r.mean_discount);
        sqlite3_bind_int   (st,10, r.discount_valid ? 1 : 0);
        step_and_finalize(st);
    }

    void upsert_sentiment(const SentimentRow& r) override {
        const char* sql =
            "INSERT INTO sentiment(date,is_total,hfs,lfs) VALUES(?,?,?,?)"
            " ON CONFLICT(date) DO UPDATE SET"
            " is_total=excluded.is_total, hfs=excluded.hfs, lfs=excluded.lfs;";
        sqlite3_stmt* st = nullptr;
        prepare(sql, &st);
        sqlite3_bind_text  (st, 1, r.date.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_double(st, 2, r.is_total);
        sqlite3_bind_double(st, 3, r.hfs);
        sqlite3_bind_double(st, 4, r.lfs);
        step_and_finalize(st);
    }

    std::vector<DailyIndicators> load_recent_indicators(int limit) override {
        std::vector<DailyIndicators> out;
        std::string sql = "SELECT date,n_up,n_down,n_flat,adl,total_turnover,"
                          "total_float_cap,turnover_rate,mean_discount,discount_valid"
                          " FROM daily_indicators ORDER BY date ASC";
        if (limit > 0) {
            // 取最新 limit 条, 再按升序; 先按 date DESC 取再翻转
            sql = "SELECT * FROM (SELECT date,n_up,n_down,n_flat,adl,total_turnover,"
                  "total_float_cap,turnover_rate,mean_discount,discount_valid"
                  " FROM daily_indicators ORDER BY date DESC LIMIT " + std::to_string(limit) +
                  ") ORDER BY date ASC";
        }
        sqlite3_stmt* st = nullptr;
        prepare(sql.c_str(), &st);
        while (sqlite3_step(st) == SQLITE_ROW) {
            DailyIndicators d{};
            d.date              = reinterpret_cast<const char*>(sqlite3_column_text(st, 0));
            d.n_up              = sqlite3_column_int64 (st, 1);
            d.n_down            = sqlite3_column_int64 (st, 2);
            d.n_flat            = sqlite3_column_int64 (st, 3);
            d.adl               = sqlite3_column_int64 (st, 4);
            d.total_turnover    = sqlite3_column_double(st, 5);
            d.total_float_cap   = sqlite3_column_double(st, 6);
            d.turnover_rate     = sqlite3_column_double(st, 7);
            d.mean_discount     = sqlite3_column_double(st, 8);
            d.discount_valid    = sqlite3_column_int   (st, 9) != 0;
            out.push_back(d);
        }
        sqlite3_finalize(st);
        return out;
    }

    std::optional<SentimentRow> get_sentiment(const std::string& d) override {
        sqlite3_stmt* st = nullptr;
        prepare("SELECT date,is_total,hfs,lfs FROM sentiment WHERE date=?", &st);
        sqlite3_bind_text(st, 1, d.c_str(), -1, SQLITE_TRANSIENT);
        std::optional<SentimentRow> r;
        if (sqlite3_step(st) == SQLITE_ROW) {
            SentimentRow s{};
            s.date     = reinterpret_cast<const char*>(sqlite3_column_text(st, 0));
            s.is_total = sqlite3_column_double(st, 1);
            s.hfs      = sqlite3_column_double(st, 2);
            s.lfs      = sqlite3_column_double(st, 3);
            r = s;
        }
        sqlite3_finalize(st);
        return r;
    }

private:
    void exec_or_throw(const char* sql) {
        char* err = nullptr;
        if (sqlite3_exec(db_, sql, nullptr, nullptr, &err) != SQLITE_OK) {
            std::string e = err ? err : "unknown";
            sqlite3_free(err);
            throw std::runtime_error("sqlite3_exec 失败: " + e);
        }
    }
    void prepare(const char* sql, sqlite3_stmt** out) {
        if (sqlite3_prepare_v2(db_, sql, -1, out, nullptr) != SQLITE_OK)
            throw std::runtime_error(std::string("sqlite3_prepare_v2: ") + sqlite3_errmsg(db_));
    }
    void step_and_finalize(sqlite3_stmt* st) {
        if (sqlite3_step(st) != SQLITE_DONE) {
            std::string e = sqlite3_errmsg(db_);
            sqlite3_finalize(st);
            throw std::runtime_error("sqlite3_step: " + e);
        }
        sqlite3_finalize(st);
    }

    std::string path_;
    sqlite3*    db_ = nullptr;
};

std::unique_ptr<IStorage>
make_sqlite_storage(const std::string& db_path) {
    return std::make_unique<SqliteStorage>(db_path);
}

#else // EMOTION_WITH_SQLITE

std::unique_ptr<IStorage>
make_sqlite_storage(const std::string& /*db_path*/) {
    throw std::runtime_error("SQLite 后端未编译进二进制 (重新打开 EMOTION_WITH_SQLITE 后编译)");
}

#endif // EMOTION_WITH_SQLITE

} // namespace emotion
