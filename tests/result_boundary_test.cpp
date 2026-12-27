#include "Result.h"
#include <cassert>
#include <iostream>

int main() {
    Result r3(3, 7, 0);
    assert(r3.getScore() == 3);
    assert(r3.getPercentage() == 30.0);
    assert(r3.getStatus() == "FAIL");

    Result r4(4, 6, 0);
    assert(r4.getScore() == 4);
    assert(r4.getPercentage() == 40.0);
    assert(r4.getStatus() == "PASS");

    Result r33(33, 67, 0);
    assert(r33.getScore() == 33);
    assert(r33.getPercentage() == 33.0);
    assert(r33.getStatus() == "PASS");

    Result r32(32, 68, 0);
    assert(r32.getScore() == 32);
    assert(r32.getPercentage() == 32.0);
    assert(r32.getStatus() == "FAIL");

    std::cout << "ALL RESULT BOUNDARY TESTS PASSED (3/10 FAIL, 4/10 PASS, 32% FAIL, 33% PASS)" << std::endl;
    return 0;
}
