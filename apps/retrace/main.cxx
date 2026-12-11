#include <iostream>

#include "retrace/version.hxx"

int main() {
    std::cout << "RETRACE v" << retrace::version() << "\n";
    std::cout << "Version control for the real world :)\n";
}