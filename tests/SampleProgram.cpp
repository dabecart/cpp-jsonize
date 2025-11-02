#include <iostream>
#include "SampleHeader.hpp"
#include "toJSON.gen.hpp"

int main() {
    CStruct cst = {
        .int1 = 1,
        .int2 = 2,
        .double1 = 1.0,
        .double2 = 2.0,
        .name = "hello",
        .cEnum = CEnum::ENUM_C_TYPE_1
    };

    double d = 2.0;

    CppStruct cppSt = {
        .intArray1 = {0, 1, 2, 3, 4},
        .intArray2 = {5, 6, 7, 8},
        .double1 = 1.0,
        .double2 = &d,
        .cppEnum = CppEnum::ENUM_CPP_TYPE_1,
        .vector = {cst, cst}
    };

    std::cout << toJSON(cppSt).dump(2) << std::endl;
}