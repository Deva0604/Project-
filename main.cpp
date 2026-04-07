/*
 ============================================================
  IN-MEMORY SQL QUERY ENGINE  —  C++ Advanced Project
  Supports:
    CREATE TABLE tablename (col1, col2, ...)
    INSERT INTO tablename VALUES (v1, v2, ...)
    SELECT * FROM tablename
    SELECT col1,col2 FROM tablename WHERE col = 'val'
    UPDATE tablename SET col='newval' WHERE col='oldval'
    DELETE FROM tablename WHERE col='val'
    DROP TABLE tablename
    SHOW TABLES
 ============================================================
*/

#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include <map>
#include <unordered_map>
#include <algorithm>
#include <iomanip>
#include <stdexcept>
#include <regex>

using namespace std;

// ─── Utilities ───────────────────────────────────────────

string trim(const string &s) {
    size_t start = s.find_first_not_of(" \t\r\n");
    size_t end   = s.find_last_not_of(" \t\r\n");
    return (start == string::npos) ? "" : s.substr(start, end - start + 1);
}

string toUpper(string s) {
    transform(s.begin(), s.end(), s.begin(), ::toupper);
    return s;
}

// Split by delimiter, respecting quoted strings
vector<string> splitCSV(const string &s, char delim = ',') {
    vector<string> tokens;
    string cur;
    bool inQuote = false;
    for (char c : s) {
        if (c == '\'' || c == '"') { inQuote = !inQuote; continue; }
        if (!inQuote && c == delim) { tokens.push_back(trim(cur)); cur.clear(); }
        else cur += c;
    }
    if (!cur.empty()) tokens.push_back(trim(cur));
    return tokens;
}

// Split by whitespace
vector<string> splitWS(const string &s) {
    vector<string> tokens;
    istringstream iss(s);
    string t;
    while (iss >> t) tokens.push_back(t);
    return tokens;
}

// Strip surrounding quotes
string stripQuotes(const string &s) {
    if (s.size() >= 2 && (s.front() == '\'' || s.front() == '"') && s.back() == s.front())
        return s.substr(1, s.size() - 2);
    return s;
}

// ─── Table ───────────────────────────────────────────────

struct Table {
    string name;
    vector<string> columns;
    vector<vector<string>> rows;

    int colIndex(const string &col) const {
        for (int i = 0; i < (int)columns.size(); i++)
            if (toUpper(columns[i]) == toUpper(col)) return i;
        return -1;
    }

    // Pretty-print rows to console
    void printResult(const vector<string> &cols, const vector<vector<string>> &data) const {
        // Compute column widths
        vector<size_t> widths(cols.size());
        for (size_t i = 0; i < cols.size(); i++)
            widths[i] = cols[i].size();
        for (auto &row : data)
            for (size_t i = 0; i < cols.size() && i < row.size(); i++)
                widths[i] = max(widths[i], row[i].size());

        // Border
        auto printBorder = [&]() {
            cout << "+";
            for (size_t i = 0; i < cols.size(); i++)
                cout << string(widths[i] + 2, '-') << "+";
            cout << "\n";
        };

        printBorder();
        // Header
        cout << "|";
        for (size_t i = 0; i < cols.size(); i++)
            cout << " " << left << setw(widths[i]) << cols[i] << " |";
        cout << "\n";
        printBorder();
        // Rows
        if (data.empty()) {
            cout << "| " << left << setw(2) << "(empty set)" << " |\n";
        } else {
            for (auto &row : data) {
                cout << "|";
                for (size_t i = 0; i < cols.size(); i++) {
                    string val = (i < row.size()) ? row[i] : "NULL";
                    cout << " " << left << setw(widths[i]) << val << " |";
                }
                cout << "\n";
            }
        }
        printBorder();
        cout << data.size() << " row(s) in set.\n";
    }
};

// ─── Database (collection of tables in RAM) ──────────────

class Database {
    unordered_map<string, Table> tables;

    // Parse simple WHERE: col='val' or col=val
    bool evalWhere(const Table &tbl, const vector<string> &row,
                   const string &col, const string &val) {
        int idx = tbl.colIndex(col);
        if (idx < 0) throw runtime_error("Column '" + col + "' not found");
        return (idx < (int)row.size()) && (row[idx] == val);
    }

    // Extract WHERE clause parts: returns {col, val} or {"",""} if none
    pair<string,string> parseWhere(const string &whereClause) {
        if (whereClause.empty()) return {"",""};
        // supports: col = 'val'  or  col='val'  or  col=val
        regex re(R"((\w+)\s*=\s*'?\"?([^'\"]+)'?\"?)");
        smatch m;
        string wc = whereClause;
        if (regex_search(wc, m, re))
            return {m[1], trim(m[2])};
        throw runtime_error("Invalid WHERE clause: " + whereClause);
    }

    // Get table (throws if missing)
    Table &getTable(const string &name) {
        auto it = tables.find(toUpper(name));
        if (it == tables.end())
            throw runtime_error("Table '" + name + "' does not exist.");
        return it->second;
    }

public:

    // ── CREATE TABLE ─────────────────────────────────────
    // CREATE TABLE name (col1, col2, col3)
    void execCreate(const string &sql) {
        // Extract name and columns
        regex re(R"(CREATE\s+TABLE\s+(\w+)\s*\(([^)]+)\))", regex::icase);
        smatch m;
        if (!regex_search(sql, m, re))
            throw runtime_error("Syntax error in CREATE TABLE.");

        string tname = toUpper(m[1]);
        if (tables.count(tname))
            throw runtime_error("Table '" + tname + "' already exists.");

        Table t;
        t.name = tname;
        for (auto &col : splitCSV(m[2]))
            t.columns.push_back(trim(col));

        tables[tname] = t;
        cout << "Table '" << tname << "' created.\n";
    }

    // ── INSERT INTO ──────────────────────────────────────
    // INSERT INTO name VALUES (v1, v2, v3)
    void execInsert(const string &sql) {
        regex re(R"(INSERT\s+INTO\s+(\w+)\s+VALUES\s*\(([^)]+)\))", regex::icase);
        smatch m;
        if (!regex_search(sql, m, re))
            throw runtime_error("Syntax error in INSERT INTO.");

        Table &tbl = getTable(m[1]);
        vector<string> vals = splitCSV(m[2]);

        if (vals.size() != tbl.columns.size())
            throw runtime_error("Column count mismatch: expected " +
                to_string(tbl.columns.size()) + ", got " + to_string(vals.size()));

        vector<string> row;
        for (auto &v : vals) row.push_back(stripQuotes(v));
        tbl.rows.push_back(row);
        cout << "1 row inserted.\n";
    }

    // ── SELECT ───────────────────────────────────────────
    // SELECT * FROM name [WHERE col='val']
    // SELECT col1,col2 FROM name [WHERE col='val']
    void execSelect(const string &sql) {
        regex re(R"(SELECT\s+(.+?)\s+FROM\s+(\w+)(?:\s+WHERE\s+(.+))?$)", regex::icase);
        smatch m;
        if (!regex_search(sql, m, re))
            throw runtime_error("Syntax error in SELECT.");

        string colsPart = trim(m[1]);
        Table &tbl = getTable(m[2]);
        string whereClause = trim(m[3]);

        // Resolve columns to print
        vector<string> selCols;
        vector<int>    selIdx;

        if (colsPart == "*") {
            selCols = tbl.columns;
            for (int i = 0; i < (int)tbl.columns.size(); i++) selIdx.push_back(i);
        } else {
            for (auto &c : splitCSV(colsPart)) {
                int idx = tbl.colIndex(c);
                if (idx < 0) throw runtime_error("Column '" + c + "' not found.");
                selCols.push_back(tbl.columns[idx]);
                selIdx.push_back(idx);
            }
        }

        // Filter rows
        auto [wcol, wval] = parseWhere(whereClause);

        vector<vector<string>> result;
        for (auto &row : tbl.rows) {
            if (!wcol.empty() && !evalWhere(tbl, row, wcol, wval)) continue;
            vector<string> r;
            for (int idx : selIdx)
                r.push_back(idx < (int)row.size() ? row[idx] : "NULL");
            result.push_back(r);
        }

        tbl.printResult(selCols, result);
    }

    // ── UPDATE ───────────────────────────────────────────
    // UPDATE name SET col='newval' WHERE col='oldval'
    void execUpdate(const string &sql) {
        regex re(R"(UPDATE\s+(\w+)\s+SET\s+(.+?)\s+WHERE\s+(.+)$)", regex::icase);
        smatch m;
        if (!regex_search(sql, m, re))
            throw runtime_error("Syntax error in UPDATE.");

        Table &tbl = getTable(m[1]);
        auto [setCol, setVal] = parseWhere(m[2]);
        auto [wcol,  wval]   = parseWhere(m[3]);

        int setIdx = tbl.colIndex(setCol);
        if (setIdx < 0) throw runtime_error("Column '" + setCol + "' not found.");

        int count = 0;
        for (auto &row : tbl.rows) {
            if (!wcol.empty() && !evalWhere(tbl, row, wcol, wval)) continue;
            if (setIdx < (int)row.size()) { row[setIdx] = setVal; count++; }
        }
        cout << count << " row(s) updated.\n";
    }

    // ── DELETE FROM ──────────────────────────────────────
    // DELETE FROM name WHERE col='val'
    // DELETE FROM name   (deletes all)
    void execDelete(const string &sql) {
        regex re(R"(DELETE\s+FROM\s+(\w+)(?:\s+WHERE\s+(.+))?$)", regex::icase);
        smatch m;
        if (!regex_search(sql, m, re))
            throw runtime_error("Syntax error in DELETE FROM.");

        Table &tbl = getTable(m[1]);
        string whereClause = trim(m[2]);

        if (whereClause.empty()) {
            int n = tbl.rows.size();
            tbl.rows.clear();
            cout << n << " row(s) deleted.\n";
            return;
        }

        auto [wcol, wval] = parseWhere(whereClause);
        int before = tbl.rows.size();
        tbl.rows.erase(
            remove_if(tbl.rows.begin(), tbl.rows.end(),
                [&](const vector<string> &row){ return evalWhere(tbl, row, wcol, wval); }),
            tbl.rows.end()
        );
        cout << (before - (int)tbl.rows.size()) << " row(s) deleted.\n";
    }

    // ── DROP TABLE ───────────────────────────────────────
    void execDrop(const string &sql) {
        regex re(R"(DROP\s+TABLE\s+(\w+))", regex::icase);
        smatch m;
        if (!regex_search(sql, m, re))
            throw runtime_error("Syntax error in DROP TABLE.");
        string tname = toUpper(m[1]);
        if (!tables.count(tname))
            throw runtime_error("Table '" + tname + "' does not exist.");
        tables.erase(tname);
        cout << "Table '" << tname << "' dropped.\n";
    }

    // ── SHOW TABLES ──────────────────────────────────────
    void execShow() {
        if (tables.empty()) { cout << "(no tables)\n"; return; }
        cout << "+----------------------+\n";
        cout << "| Tables               |\n";
        cout << "+----------------------+\n";
        for (auto &[name, tbl] : tables)
            cout << "| " << left << setw(20) << name << " |\n";
        cout << "+----------------------+\n";
    }

    // ── DESCRIBE ─────────────────────────────────────────
    void execDescribe(const string &sql) {
        regex re(R"((?:DESCRIBE|DESC)\s+(\w+))", regex::icase);
        smatch m;
        if (!regex_search(sql, m, re))
            throw runtime_error("Syntax error in DESCRIBE.");
        Table &tbl = getTable(m[1]);
        cout << "+---+-------------------+\n";
        cout << "| # | Column            |\n";
        cout << "+---+-------------------+\n";
        for (int i = 0; i < (int)tbl.columns.size(); i++)
            cout << "| " << i+1 << " | " << left << setw(17) << tbl.columns[i] << " |\n";
        cout << "+---+-------------------+\n";
    }

    // ── Main Dispatcher ──────────────────────────────────
    void execute(const string &rawSQL) {
        string sql = trim(rawSQL);
        // Remove trailing semicolon
        if (!sql.empty() && sql.back() == ';') sql.pop_back();
        if (sql.empty()) return;

        string up = toUpper(sql);

        if      (up.rfind("CREATE",0)==0)   execCreate(sql);
        else if (up.rfind("INSERT",0)==0)   execInsert(sql);
        else if (up.rfind("SELECT",0)==0)   execSelect(sql);
        else if (up.rfind("UPDATE",0)==0)   execUpdate(sql);
        else if (up.rfind("DELETE",0)==0)   execDelete(sql);
        else if (up.rfind("DROP",0)==0)     execDrop(sql);
        else if (up.rfind("SHOW",0)==0)     execShow();
        else if (up.rfind("DESCRIBE",0)==0 || up.rfind("DESC ",0)==0) execDescribe(sql);
        else throw runtime_error("Unknown command. Type HELP for usage.");
    }
};

// ─── REPL ────────────────────────────────────────────────

void printBanner() {
    cout << R"(
╔══════════════════════════════════════════════════════╗
║       IN-MEMORY SQL QUERY ENGINE  v1.0  (C++)        ║
║              All data stored in RAM                  ║
╠══════════════════════════════════════════════════════╣
║  Commands:                                           ║
║  CREATE TABLE name (col1, col2, ...)                 ║
║  INSERT INTO name VALUES (v1, v2, ...)               ║
║  SELECT * FROM name [WHERE col='val']                ║
║  SELECT col1,col2 FROM name [WHERE col='val']        ║
║  UPDATE name SET col='new' WHERE col='old'           ║
║  DELETE FROM name [WHERE col='val']                  ║
║  SHOW TABLES  |  DESCRIBE name  |  DROP TABLE name   ║
║  EXIT / QUIT                                         ║
╚══════════════════════════════════════════════════════╝
)" << "\n";
}

int main() {
    printBanner();

    Database db;
    string line, sql;

    cout << "sql> ";
    while (getline(cin, line)) {
        sql += " " + trim(line);

        // Execute when semicolon found or full command detected
        bool ready = !sql.empty() && (sql.back() == ';' || sql.find(';') != string::npos);
        // Also allow single-line commands without semicolon
        string up = toUpper(trim(sql));
        if (!ready) {
            static const vector<string> singles = {
                "SHOW TABLES","EXIT","QUIT","SHOW"
            };
            for (auto &s : singles)
                if (up == s) { ready = true; break; }
        }
        // Treat ENTER on a complete-looking statement as ready
        if (!ready && !up.empty()) {
            static const vector<string> kw = {
                "SELECT","INSERT","UPDATE","DELETE","CREATE","DROP","DESCRIBE","DESC","SHOW"
            };
            for (auto &k : kw)
                if (up.rfind(k,0)==0) { ready = true; break; }
        }

        if (ready) {
            string cmd = trim(sql);
            sql.clear();
            string upCmd = toUpper(cmd);
            if (upCmd == "EXIT" || upCmd == "QUIT" ||
                upCmd == "EXIT;" || upCmd == "QUIT;") {
                cout << "Goodbye!\n";
                break;
            }
            try {
                db.execute(cmd);
            } catch (exception &e) {
                cout << "[ERROR] " << e.what() << "\n";
            }
        }
        cout << "\nsql> ";
    }

    return 0;
}