#ifndef SAMPLE_HEADER_h
#define SAMPLE_HEADER_h

#include <string>
#include <array>
#include <vector>

typedef int     Integer;
typedef double  Double;

// C like enum.
typedef enum {
    ENUM_C_TYPE_1 = 1,
    ENUM_C_TYPE_2
} CEnum;

// C++ like enum.
enum CppEnum {
    ENUM_CPP_TYPE_1 = 1,
    ENUM_CPP_TYPE_2
};

// C like struct.
typedef struct {
    Integer int1;
    Integer int2;
    Double double1;
    Double double2;
    std::string name;
    CEnum cEnum;
} CStruct;

// C++ like struct.
struct CppStruct {
    Integer intArray1[5];
    Integer intArray2[SAMPLE_EXTERNAL_DEFINE];
    Double double1;
    Double* double2;
    CppEnum cppEnum;
    std::vector<CStruct> vector;
};

// Multistruct, defined as C and C++.
typedef struct BigStruct {
    CStruct c;
    CppStruct cpp;
} LargeStruct;

#endif // SAMPLE_HEADER_h