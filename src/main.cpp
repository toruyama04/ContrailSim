#include "Application.h"

#include <iostream>

int main() {

    try
    {
        // FluidApplication::Application app;
        // app.Run();
    }
    catch (const std::exception& e) {
        std::cout << e.what() << std::endl;
        return 1;
    }

    return 0;
} 