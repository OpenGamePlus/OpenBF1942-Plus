// MemeFile 2.0 menus (menu/<name> in menu.rfa): a port of tools/meme.py's reader. Named objects are shared across
// files and a reference by name loads menu/<name>. Spec: docs/formats/meme.md
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace obf {

struct MemeObject {
    struct Value {
        double num = 0;                       // f, i, B, b, c
        std::string str;                      // s, p; w as Latin-1 ('?' beyond)
        MemeObject* obj = nullptr;            // o; nullptr: a null record
        std::vector<MemeObject*> list;        // L
    };
    std::string cls, name;  // cls without dice::meme::; empty cls: a reference by name that did not resolve
    std::map<std::string, Value> fields;  // by meme.py's field name

    MemeObject* obj(const std::string& f) const;
    double num(const std::string& f) const;  // 0 when absent
    const std::string& str(const std::string& f) const;
};

class Meme {
public:
    // load(name): the bytes of menu/<name>; throws when there is no such file.
    using Loader = std::function<std::vector<uint8_t>(const std::string& name)>;
    explicit Meme(Loader load) : load_(std::move(load)) {}
    // The root of menu/<name>, loading it (and the files it references) once. Throws std::runtime_error on a broken file.
    MemeObject* file(const std::string& name);
    MemeObject* named(const std::string& name) const;  // a named object loaded so far, else nullptr

    std::map<std::string, int> records;  // records read per class ("" null or reference), the root of each file too
    int unresolved = 0;                  // references by name to no object and no file

private:
    MemeObject* parse(const std::vector<uint8_t>& d, const std::string& file_name);
    Loader load_;
    std::vector<std::unique_ptr<MemeObject>> store_;
    std::map<std::string, MemeObject*> names_;  // by name as written; file roots under their file name
    int depth_ = 0;                             // nesting of records and files being read
};

}  // namespace obf
