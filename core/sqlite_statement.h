#pragma once

// Requête SQLite préparée, à portée de bloc (issue #26) : partagée par les modules qui lisent ou
// écrivent la base unique (USB, CD, pochettes, tuner). Aucune règle métier ici.

#include <sqlite3.h>

#include <cstdint>
#include <string>

namespace cdp {

class SqlStatement {
public:
    SqlStatement(sqlite3* db, const std::string& sql) {
        ok_ = sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt_, nullptr) == SQLITE_OK;
    }
    ~SqlStatement() { sqlite3_finalize(stmt_); }
    SqlStatement(const SqlStatement&) = delete;
    SqlStatement& operator=(const SqlStatement&) = delete;

    bool ok() const { return ok_; }
    sqlite3_stmt* get() const { return stmt_; }

    void bindText(const std::string& value) {
        sqlite3_bind_text(stmt_, ++bind_, value.c_str(), static_cast<int>(value.size()),
                          SQLITE_TRANSIENT);
    }
    void bindInt(int64_t value) { sqlite3_bind_int64(stmt_, ++bind_, value); }
    void bindReal(double value) { sqlite3_bind_double(stmt_, ++bind_, value); }
    void bindBlob(const std::string& value) {
        sqlite3_bind_blob(stmt_, ++bind_, value.data(), static_cast<int>(value.size()),
                          SQLITE_TRANSIENT);
    }

    // SQLITE_ROW, SQLITE_DONE ou une erreur
    int step() { return sqlite3_step(stmt_); }
    void reset() {
        sqlite3_reset(stmt_);
        sqlite3_clear_bindings(stmt_);
        bind_ = 0;
    }

    std::string text() {
        const unsigned char* value = sqlite3_column_text(stmt_, column_);
        const int size = sqlite3_column_bytes(stmt_, column_++);
        return value ? std::string(reinterpret_cast<const char*>(value), static_cast<size_t>(size))
                     : std::string();
    }
    int64_t integer() { return sqlite3_column_int64(stmt_, column_++); }
    double real() { return sqlite3_column_double(stmt_, column_++); }
    std::string blob() {
        const void* value = sqlite3_column_blob(stmt_, column_);
        const int size = sqlite3_column_bytes(stmt_, column_++);
        return value ? std::string(static_cast<const char*>(value), static_cast<size_t>(size))
                     : std::string();
    }
    void startRow() { column_ = 0; }

private:
    sqlite3_stmt* stmt_{nullptr};
    bool ok_{false};
    int bind_{0};
    int column_{0};
};

} // namespace cdp
