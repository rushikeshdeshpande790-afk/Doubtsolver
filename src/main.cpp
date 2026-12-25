#include "Server.h"
#include "third_party/httplib.h"

#include <iostream>
#include <string>

int main(int argc, char* argv[]) {
    int port = 8080;
    if (argc >= 2) {
        try {
            port = std::stoi(argv[1]);
        } catch (...) {
            port = 8080;
        }
    }

    ContestServer contestServer("data");
    httplib::Server svr;

    contestServer.setupRoutes(svr, "public");

    std::cout << "Coding Contest Leaderboard server starting on http://localhost:" << port << "\n";
    std::cout << "Press Ctrl+C to stop.\n";

    if (!svr.listen("0.0.0.0", port)) {
        std::cerr << "Error: Could not bind to port " << port << "\n";
        return 1;
    }

    return 0;
}
