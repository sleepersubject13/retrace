
#include <chrono>
#include <cstdlib>
#include <future>
#include <iostream>
#include <thread>

using namespace std::chrono_literals;

int main() {
    constexpr int Iterations{100};

    for (int iteration = 0; iteration < Iterations; ++iteration) {

        std::promise<void> promise;

        auto future{promise.get_future()};

        std::jthread worker{[&promise]() { promise.set_value(); }};

        if (future.wait_for(10s) != std::future_status::ready) {

            std::cerr << "Future timed out\n";

            return EXIT_FAILURE;
        }

        future.get();

        worker.join();
    }

    std::cout << "Completed " << Iterations << " promise/future iterations\n";

    return EXIT_SUCCESS;
}
