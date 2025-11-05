/**
 * jsonize.cpp
 * Written by @dabecart, 2025.
 * 
 * Parses C and C++ headers to generate toJSON function for each struct and enum inside.
 * 
 * cpp-jsonize is available under the MIT license. Read the LICENSE file for more information.
 */


#include <clang-c/Index.h>
#include <argparse/argparse.hpp>

#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <string.h>
#include <set>
#include <map>
#include <filesystem>
#include <algorithm>

#include <unistd.h>
#include <fcntl.h>

// Max recursion depth.
const int MAX_DEPTH = 10;
const char* DEFAULT_OUTPUT = "toJSON";

bool verbose = false;
bool addBinaryField = false;

// Objects.
struct Field {
    std::string name;
    std::string type;
    bool isBitfield;
    int bits;
};

struct StructInfo {
    std::string name;
    std::vector<Field> fields;
};

struct EnumInfo {
    std::string name;
    std::vector<std::string> values;
};

struct TypedefInfo {
    std::string name;
    // Spelling returned by clang for the underlying type (may include brackets).
    std::string underlying; 
};

// Collections of objects.
std::vector<StructInfo> structs;
std::vector<EnumInfo> enums;
std::vector<TypedefInfo> typedefs;

// Track functions already generated
std::set<std::string> generatedTypes;
// Track the aliases of typedefs.
std::map<std::string, std::string> typedefAliases;

static std::string trim(const std::string &s) {
    size_t a = 0, b = s.size();
    while (a < b && isspace((unsigned char)s[a])) ++a;
    while (b > a && isspace((unsigned char)s[b-1])) --b;
    return s.substr(a, b-a);
}

bool isPointerType(const std::string& t) {
    return t.find('*') != std::string::npos;
}

std::string resolveAliasRecursive(const std::string &type, int depth=0) {
    if (depth > 20) return type;
    std::string t = trim(type);
    // If the type contains array brackets, keep them but resolve the element.
    auto pos = t.find('[');
    if (pos != std::string::npos) {
        std::string elem = trim(t.substr(0, pos));
        std::string rest = t.substr(pos); // Keep bracket content verbatim.
        if (typedefAliases.count(elem)) {
            return resolveAliasRecursive(typedefAliases[elem], depth+1) + rest;
        } else {
            return elem + rest;
        }
    }

    // Pointer handling: resolve base if typedef to pointer-to-something.
    if (typedefAliases.count(t)) {
        return resolveAliasRecursive(typedefAliases[t], depth+1);
    }
    return t;
}

bool isBasicName(const std::string &t) {
    static std::set<std::string> basic = {
        "char", "signed char", "unsigned char",
        "short", "signed short", "unsigned short",
        "int", "signed int", "unsigned int",
        "long", "signed long", "unsigned long",
        "long long", "signed long long", "unsigned long long",
        "float", "double", "bool",
        "std::string"
    };
    return basic.count(t) > 0;
}

bool isBasicType(const std::string &typeRaw) {
    std::string type = trim(typeRaw);
    // Strip const qualifier.
    if (type.rfind("const ", 0) == 0) type = trim(type.substr(6));
    // If array, examine element.
    auto pos = type.find('[');
    if (pos != std::string::npos) return isBasicType(type.substr(0, pos));
    if (isPointerType(type)) return isBasicType(type.substr(0, type.find('*')));

    // Resolve aliases.
    std::string resolved = resolveAliasRecursive(type);
    // Remove qualifiers like "signed" prefix and repeated spaces for matching.
    std::string norm;
    bool lastSpace=false;
    for (char c : resolved) {
        if (isspace((unsigned char)c)) {
            if (!lastSpace) { 
                norm.push_back(' '); 
                lastSpace=true; 
            }
        } else { 
            norm.push_back(c); 
            lastSpace=false; 
        }
    }
    resolved = trim(norm);
    return isBasicName(resolved);
}

bool isContainerType(const std::string &type) {
    return type.find("std::vector") != std::string::npos ||
           type.find("std::array") != std::string::npos;
}

std::string getContainedType(const std::string &type) {
    std::string trimmed = type;
    trimmed.erase(std::remove_if(trimmed.begin(), trimmed.end(), ::isspace), trimmed.end());

    // Handle std::vector<T>
    if (trimmed.rfind("std::vector<", 0) == 0) {
        size_t start = trimmed.find('<') + 1;
        size_t end = trimmed.rfind('>');
        if (start != std::string::npos && end != std::string::npos && end > start)
            return trimmed.substr(start, end - start);
    }

    // handle std::array<T, N>
    if (trimmed.rfind("std::array<", 0) == 0) {
        size_t start = trimmed.find('<') + 1;
        size_t comma = trimmed.find(',', start);
        if (start != std::string::npos && comma != std::string::npos && comma > start)
            return trimmed.substr(start, comma - start);
    }

    // Fallback: no known container pattern.
    return "";
}

bool isArrayType(const std::string &type) {
    return type.find('[') != std::string::npos && type.find(']') != std::string::npos;
}

bool isFromUserFile(CXCursor cursor, const std::vector<std::string>& inputHeaders) {
    CXSourceLocation location = clang_getCursorLocation(cursor);
    CXFile file = nullptr;
    unsigned line = 0, column = 0, offset = 0;
    clang_getSpellingLocation(location, &file, &line, &column, &offset);

    if (!file) return false;

    CXString filenameCX = clang_getFileName(file);
    const char* cstr = clang_getCString(filenameCX);
    if (!cstr) {
        clang_disposeString(filenameCX);
        return false;
    }

    std::string filename = cstr;
    clang_disposeString(filenameCX);

    if (filename.empty()) return false;

    std::string fileBase;
    try {
        fileBase = std::filesystem::path(filename).filename().string();
    } catch (...) {
        return false;
    }

    for (const auto& h : inputHeaders) {
        std::string inputBase;
        try {
            inputBase = std::filesystem::path(h).filename().string();
        } catch (...) {
            continue;
        }
        if (inputBase == fileBase)
            return true;
    }

    return false;
}

std::string resolveTypeName(CXType type) {
    CXString name = clang_getTypeSpelling(type);
    std::string n = clang_getCString(name);
    clang_disposeString(name);

    // Handle typedef -> struct alias resolution.
    auto it = typedefAliases.find(n);
    if (it != typedefAliases.end()) {
        n = it->second;
    }

    return n;
}

void extractStructFields(CXCursor structCursor, StructInfo& s) {
    clang_visitChildren(structCursor,
        [](CXCursor c, CXCursor parent, CXClientData data) {
            StructInfo* s = static_cast<StructInfo*>(data);
            if (clang_getCursorKind(c) == CXCursor_FieldDecl) {
                CXString fname = clang_getCursorSpelling(c);
                const char* fnameC = clang_getCString(fname);
                std::string fieldName = fnameC ? fnameC : "";
                clang_disposeString(fname);

                CXType fieldType = clang_getCursorType(c);
                std::string typeStr = resolveTypeName(fieldType);

                bool isBitfield = clang_Cursor_isBitField(c);
                int bits = isBitfield ? clang_getFieldDeclBitWidth(c) : 0;

                s->fields.push_back({fieldName, typeStr, isBitfield, bits});
            }
            return CXChildVisit_Continue;
        }, &s);
}

void extractEnumValues(CXCursor enumCursor, EnumInfo& e) {
    clang_visitChildren(enumCursor,
        [](CXCursor c, CXCursor parent, CXClientData data) {
            EnumInfo* e = static_cast<EnumInfo*>(data);
            if (clang_getCursorKind(c) == CXCursor_EnumConstantDecl) {
                CXString cname = clang_getCursorSpelling(c);
                const char* cc = clang_getCString(cname);
                if (cc) e->values.push_back(cc);
                clang_disposeString(cname);
            }
            return CXChildVisit_Continue;
        }, &e);
}

CXChildVisitResult visitorFunction(CXCursor cursor, CXCursor parent, CXClientData client_data) {
    auto* inputHeaders = static_cast<std::vector<std::string>*>(client_data);
    CXCursorKind kind = clang_getCursorKind(cursor);

    if (kind == CXCursor_StructDecl || kind == CXCursor_EnumDecl ||
        kind == CXCursor_TypedefDecl || kind == CXCursor_UnionDecl) {

        if (!isFromUserFile(cursor, *inputHeaders))
            return CXChildVisit_Recurse;

        CXString nameCX = clang_getCursorSpelling(cursor);
        const char* nameC = clang_getCString(nameCX);
        std::string name = nameC ? nameC : "";
        clang_disposeString(nameCX);

        // STRUCTS / UNIONS 
        if (kind == CXCursor_StructDecl || kind == CXCursor_UnionDecl) {
            if (name.empty()) return CXChildVisit_Recurse;
            
            StructInfo s;
            s.name = name;
            extractStructFields(cursor, s);
            if (!s.fields.empty()) {
                structs.push_back(std::move(s));
                if(verbose) std::cout << "Parsed struct " << name << std::endl;
            }
            
            // ENUMS 
        } else if (kind == CXCursor_EnumDecl) {
            if (name.empty()) return CXChildVisit_Recurse; 

            EnumInfo e;
            e.name = name;
            extractEnumValues(cursor, e);
            if (!e.values.empty()) {
                enums.push_back(std::move(e));
                if(verbose) std::cout << "Parsed enum " << name << std::endl;
            }

        // TYPEDEF DECLARATIONS 
        } else if (kind == CXCursor_TypedefDecl) {
            // Obtain underlying type and kind.
            CXType underlyingType = clang_getTypedefDeclUnderlyingType(cursor);
            CXCursor underlyingCursor = clang_getTypeDeclaration(underlyingType);
            CXCursorKind underlyingKind = clang_getCursorKind(underlyingCursor);

            CXString tname = clang_getCursorSpelling(cursor);
            std::string typedefName = clang_getCString(tname);
            clang_disposeString(tname);

            // Get a textual spelling of the underlying type (may include array bracket or macros).
            CXString underSpellingCX = clang_getTypeSpelling(underlyingType);
            std::string underSpelling = clang_getCString(underSpellingCX);
            clang_disposeString(underSpellingCX);
            underSpelling = trim(underSpelling);

            // STRUCT / UNION in typedef 
            if (underlyingKind == CXCursor_StructDecl || underlyingKind == CXCursor_UnionDecl) {
                CXString snameCX = clang_getCursorSpelling(underlyingCursor);
                std::string structName = clang_getCString(snameCX);
                clang_disposeString(snameCX);

                if (structName.empty()) {
                    // Anonymous struct inside typedef: treat typedef name as the struct name.
                    StructInfo s;
                    s.name = typedefName;
                    extractStructFields(underlyingCursor, s);
                    if (!s.fields.empty()) {
                        structs.push_back(std::move(s));
                        if(verbose) std::cout << "Found anonymous struct" << std::endl;
                    } 
                } else {
                    // typedefName aliases an existing struct name.
                    typedefAliases[typedefName] = structName;
                    if(verbose) std::cout << "Found alias: typedef struct " << typedefName << " {...} " << structName << std::endl;
                }
            }
            // ENUM in typedef
            else if (underlyingKind == CXCursor_EnumDecl) {
                CXString enameCX = clang_getCursorSpelling(underlyingCursor);
                std::string enumName = clang_getCString(enameCX);
                clang_disposeString(enameCX);

                if (enumName.empty()) {
                    EnumInfo e;
                    e.name = typedefName;
                    extractEnumValues(underlyingCursor, e);
                    if (!e.values.empty()) {
                        enums.push_back(std::move(e));
                        if(verbose) std::cout << "Found anonymous enum" << std::endl;
                    } 
                } else {
                    typedefAliases[typedefName] = enumName;
                    if(verbose) std::cout << "Found alias: typedef enum " << typedefName << " {...} " << enumName << std::endl;
                }
            }
            else {
                // Other underlying types (builtins, arrays, pointers, other typedefs)
                // Record typedef textual mapping so resolveTypeName / isBasicType can use it.
                typedefAliases[typedefName] = underSpelling;
                TypedefInfo td{typedefName, underSpelling};
                typedefs.push_back(std::move(td));
            }
        }

        return CXChildVisit_Recurse;
    }

    return CXChildVisit_Recurse;
}

void parseHeaders(const std::vector<std::string>& headers, std::string compilerFlags, bool headersFoldersIncluded) {
    char tmpName[] = "/tmp/masterXXXXXX";  

    // mkstemp replaces XXXXXX with a unique suffix and returns fd.
    int fd = mkstemp(tmpName);
    if (fd == -1) {
        perror("mkstemp");
        return;
    }

    close(fd);

    std::ofstream masterFile(tmpName);
    if (!masterFile.is_open()) {
        std::cerr << "Failed to open temporary file for writing" << std::endl;
        std::remove(tmpName);
        return;
    }

    // On the temporary file add all headers as #include. We'll compile this single header file.
    for (const auto& header : headers) {
        masterFile << "#include \"" << header << "\"\n";
    }
    masterFile.close();

    // Arguments to be passed to the clang compiler.
    std::vector<const char*> compilerArgs = {
        "-x", "c++",    // Take .h headers as .hpp headers.
        "-I."           // Use the pwd as include entry point.
    };

    // Add parent folders of passed headers as -I flags.
    if(headersFoldersIncluded) {
        std::set<std::string> includeDirs;
        for (const auto& header : headers) {
            try {
                auto dir = std::filesystem::path(header).parent_path();
                if (!dir.empty()) {
                    includeDirs.insert(dir.string());
                }
            } catch (const std::exception& e) {
                std::cerr << "Warning: could not process path " << header << ": " << e.what() << "\n";
            }
        }
    
        for (const auto& dir : includeDirs) {
            std::string inc = "-I" + dir;
            // strdup ensures memory stays valid
            compilerArgs.push_back(strdup(inc.c_str()));  
        }
    }

    // Pass to the compiler the flags given by the user.
    if(compilerFlags.length() > 0) {
        size_t pos = compilerFlags.find(',');
        
        size_t initialPos = 0;
        std::string singleArg;
        // Split the external compilerFlags.
        while(pos != std::string::npos) {
            singleArg = "-" + compilerFlags.substr(initialPos, pos - initialPos);
            compilerArgs.push_back(strdup(singleArg.c_str()));
            initialPos = pos + 1;
    
            pos = compilerFlags.find(',', initialPos);
        }

        singleArg = "-" + compilerFlags.substr(initialPos, compilerFlags.length() - initialPos);
        compilerArgs.push_back(strdup(singleArg.c_str()));
    }

    // Process the master header.
    CXIndex index = clang_createIndex(0, 0);
    CXTranslationUnit unit = clang_parseTranslationUnit(
        index,
        tmpName,
        compilerArgs.data(), static_cast<int>(compilerArgs.size()),
        nullptr, 0,
        CXTranslationUnit_None
    );

    if (!unit) {
        std::cerr << "Failed to parse master header file" << std::endl;
        clang_disposeIndex(index);
        std::remove(tmpName);
        return;
    }

    CXCursor cursor = clang_getTranslationUnitCursor(unit);
    clang_visitChildren(cursor, visitorFunction, (CXClientData)&headers);

    clang_disposeTranslationUnit(unit);
    clang_disposeIndex(index);

    // Remove temporary file
    std::remove(tmpName);
}

// Recursive JSON generator with depth limit
std::string generateJSONFunction(const StructInfo& s, int depth=0) {
    if (generatedTypes.count(s.name) > 0) return "";
    if (depth > MAX_DEPTH) return "";
    generatedTypes.insert(s.name);

    std::string code = "nlohmann::ordered_json toJSON(const " + s.name + "& obj) {\n";
    code += "    nlohmann::ordered_json json;\n";
    code += "    json[\"type\"] = \"" + s.name + "\";\n";

    for (const auto& f : s.fields) {
        // TYPE
        code += "    json[\"" + f.name + "\"][\"type\"] = \"" + f.type + "\";\n";

        // VALUE
        if (isPointerType(f.type)) {
            std::string base = trim(f.type.substr(0, f.type.find('*')));
            code += "    if (obj." + f.name + " != nullptr) {\n";
            if (isBasicType(base)) {
                code += "        json[\"" + f.name + "\"][\"value\"] = *obj." + f.name + ";\n";
            } else {
                code += "        json[\"" + f.name + "\"][\"value\"] = toJSON(*obj." + f.name + ");\n";
            }
            code += "    } else json[\"" + f.name + "\"][\"value\"] = nullptr;\n";
        } 
        else if (isArrayType(f.type)) {
            std::string elemType = f.type.substr(0, f.type.find('['));
            std::string size_str = f.type.substr(f.type.find('[')+1, f.type.find(']')-f.type.find('[')-1);

            code += "    json[\"" + f.name + "\"][\"value\"] = nlohmann::ordered_json::array();\n";
            code += "    for (int i = 0; i < " + size_str + "; ++i) {\n";
            if (isBasicType(elemType)) {
                code += "        json[\"" + f.name + "\"][\"value\"].push_back(obj." + f.name + "[i]);\n";
            } else {
                code += "        json[\"" + f.name + "\"][\"value\"].push_back(toJSON(obj." + f.name + "[i]));\n";
            }
            code += "    }\n";
        }
        else if (isBasicType(f.type)) {
            code += "    json[\"" + f.name + "\"][\"value\"] = obj." + f.name + ";\n";
        }
        else if (isContainerType(f.type)) {
            code += "    json[\"" + f.name + "\"][\"value\"] = nlohmann::ordered_json::array();\n";
            if(isBasicType(getContainedType(f.type))) {
                code += "    for (auto& v : obj." + f.name + ") json[\"" + f.name + "\"][\"value\"].push_back(v);\n";
            } else {
                code += "    for (auto& v : obj." + f.name + ") json[\"" + f.name + "\"][\"value\"].push_back(toJSON(v));\n";
            }
        }
        else {
            // Complex type: call toJSON recursively and include binary of the field as whole object.
            code += "    json[\"" + f.name + "\"][\"value\"] = toJSON(obj." + f.name + ");\n";
        }
        
        // BITS
        if (f.isBitfield) {
            code += "    json[\"" + f.name + "\"][\"bits\"] = " +  std::to_string(f.bits) + " ;\n";
        }
        
        // BINARY
        if (addBinaryField && !f.isBitfield) { // Cannot do casts of bitfields.
            if (isPointerType(f.type)) {
                code += "    json[\"" + f.name + "\"][\"binary\"] = base64_encode(reinterpret_cast<const unsigned char*>(obj." + f.name + "), sizeof(*obj." + f.name + "));\n";
            } 
            else if (isArrayType(f.type)) {
                std::string elemType = f.type.substr(0, f.type.find('['));
                std::string size_str = f.type.substr(f.type.find('[')+1, f.type.find(']')-f.type.find('[')-1);

                code += "    json[\"" + f.name + "\"][\"binary\"] = nlohmann::ordered_json::array();\n";
                code += "    for (int i = 0; i < " + size_str + "; ++i) {\n";
                code += "        json[\"" + f.name + "\"][\"binary\"].push_back(base64_encode(reinterpret_cast<const unsigned char*>(&obj." + f.name + "[i]), sizeof(obj." + f.name + "[i])));\n";
                code += "    }\n";
            }
            else if (isContainerType(f.type)) {
                code += "    json[\"" + f.name + "\"][\"binary\"] = nlohmann::ordered_json::array();\n";
                code += "    for (auto& v : obj." + f.name + ") json[\"" + f.name + "\"][\"binary\"].push_back(base64_encode(reinterpret_cast<const unsigned char*>(&v), sizeof(v)));\n";
            }
            else if (f.type.find("std::string") != std::string::npos) {
                code += "    json[\"" + f.name + "\"][\"binary\"] = base64_encode(reinterpret_cast<const unsigned char*>(obj." + f.name + ".c_str()), obj." + f.name + ".length());\n";
            }
            else {
                code += "    json[\"" + f.name + "\"][\"binary\"] = base64_encode(reinterpret_cast<const unsigned char*>(&obj." + f.name + "), sizeof(obj." + f.name + "));\n";
            }
        }

        code += "\n";
    }

    code += "    return json;\n}\n\n";
    return code;
}

std::string generateJSONFunction(const EnumInfo& e) {
    if (generatedTypes.count(e.name) > 0) return "";
    generatedTypes.insert(e.name);

    std::string code = "nlohmann::ordered_json toJSON(const " + e.name + "& obj) {\n";
    code += "    nlohmann::ordered_json json;\n";
    code += "    json[\"type\"] = \"" + e.name + "\";\n";
    code += "    json[\"int\"] = static_cast<int>(obj);\n";
    code += "    switch(obj) {\n";
    for (const auto& v : e.values) {
        code += "        case " + e.name + "::" + v + ": json[\"name\"] = \"" + v + "\"; break;\n";
    }
    code += "        default: break;\n";
    code += "    }\n";
    code += "    return json;\n}\n\n";
    return code;
}

std::string generateTemplateDispatcher() {
    std::string code = "template<typename T>\nnlohmann::ordered_json toJSON(const T& obj) {\n";
    for (const auto& t : generatedTypes) {
        code += "    if constexpr (std::is_same_v<T, " + t + ">) return toJSON(obj);\n";
    }
    code += "    else static_assert(sizeof(T) == 0, \"toJSON not implemented for this type\");\n";
    code += "}\n";
    return code;
}

std::string generateHeaderDefinitions() {
    std::string code = ""; 
    for (const auto& t : generatedTypes) {
        code += "nlohmann::ordered_json toJSON(const " + t + "& obj);\n";
    }
    return code;
}

void generateHeaderFile(std::vector<std::string> &headers, std::string outputName)  {
    std::ofstream out(outputName + ".gen.hpp");
    out << "// This file has been autogenerated by the cpp-jsonize program.\n";
    out << "#ifndef TO_JSON_h \n";
    out << "#define TO_JSON_h \n";
    out << "\n";

    out << "#include <nlohmann/json.hpp>\n";
    out << "#include \"base64.hpp\"\n";
    out << "\n";

    for (const auto& h : headers) {
        // Extract only the filename.
        std::string filename = std::filesystem::path(h).filename().string();
        out << "#include \"" << filename << "\"\n";
    } 
    out << "\n";

    out << "template<typename T>\n";
    out << "nlohmann::ordered_json toJSON(const T& obj);\n";
    out << "\n";

    out << generateHeaderDefinitions();
    out << "\n";

    out << generateTemplateDispatcher();
    out << "\n";

    out << "#endif // TO_JSON_h\n";
}

void generateCppFile(std::string outputName) {
    std::ofstream out(outputName + ".gen.cpp");
    out << "// This file has been autogenerated by the cpp-jsonize program.\n";
    out << "#include \"toJSON.gen.hpp\" \n";
    out << "\n";

    for (const auto& e : enums) out << generateJSONFunction(e);
    for (const auto& s : structs) out << generateJSONFunction(s);
}

int main(int argc, char** argv) {
    argparse::ArgumentParser parser(argv[0], "1.0", argparse::default_arguments::none);
    parser.add_description("Parses C and C++ headers to generate toJSON function for each struct and enum inside.");
    parser.add_epilog("Written by @dabecart, 2025.");

    parser.add_argument("-h", "--help")
          .action([&](const std::string& s) {
            std::cout << parser.help().str();
          })
          .default_value(false)
          .help("Shows this help message.")
          .implicit_value(true)
          .nargs(0);
    parser.add_argument("-v", "--verbose")
          .help("Prints extra information during runtime.")
          .default_value(verbose)
          .implicit_value(!verbose);
    parser.add_argument("headers")
          .help("Routes to the headers to parse.")
          .metavar("HEADERS")
          .nargs(argparse::nargs_pattern::at_least_one);
    parser.add_argument("-f", "--flags")
          .help("Flags to be passed to the compiler. Must be a string (use quotation marks). Don't include the starting dashes (-). Separate arguments with commas.")
          .metavar("FLAGS")
          .nargs(1);
    parser.add_argument("-p", "--parent")
          .help("Include the parent folder of each header in the include path as -I arguments.")
          .default_value(false)
          .implicit_value(true);
    parser.add_argument("-o", "--output")
          .help("Set the output name of the .gen.cpp and .gen.hpp files.")
          .nargs(1)
          .metavar("OUT");
    parser.add_argument("-b", "--binary")
          .help("Add a binary field in Base64 to all variables.")
          .default_value(addBinaryField)
          .implicit_value(!addBinaryField);

    try {
       parser.parse_args(argc, argv);
    } catch (const std::exception& err) {
        std::cerr << err.what() << std::endl;
        std::cerr << parser;
        std::exit(1);
    }

    std::vector<std::string> headers = parser.get<std::vector<std::string>>("headers");

    std::string flags = "";
    if(parser.is_used("-f")) flags = parser.get<std::string>("-f");
    
    bool useParentFolders = parser.get<bool>("-p");
    
    std::string outputName = DEFAULT_OUTPUT;
    if(parser.is_used("-o")) outputName = parser.get<std::string>("-o");

    verbose = parser.get<bool>("-v");
    addBinaryField = parser.get<bool>("-b");

    parseHeaders(headers, flags, useParentFolders);

    generateCppFile(outputName);
    generateHeaderFile(headers, outputName);

    return 0;
}
