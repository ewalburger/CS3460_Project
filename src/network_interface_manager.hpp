#pragma once

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

class NetworkInterfaceManager {
public:
    NetworkInterfaceManager() = default;
    explicit NetworkInterfaceManager(std::vector<std::string> interfaces)
        : interfaces_(std::move(interfaces)),
          descriptions_(interfaces_.size(), "No description") {}
    ~NetworkInterfaceManager() = default;

    std::vector<std::string> discoverInterfaces();
    void displayInterfaces() const;
    std::string selectInterface(std::size_t selection) const;

private:
    std::vector<std::string> interfaces_;
    std::vector<std::string> descriptions_;
};