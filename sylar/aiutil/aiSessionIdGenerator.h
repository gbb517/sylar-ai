#pragma once
#include <chrono>
#include <random>
#include <cstdlib>
#include <ctime>
#include <string>
#include <memory>


class AISessionIdGenerator {
public:
    typedef std::shared_ptr<AISessionIdGenerator> ptr;

    AISessionIdGenerator() {
        std::srand(static_cast<unsigned>(std::time(nullptr)));
    }
    
    std::string generate();
};