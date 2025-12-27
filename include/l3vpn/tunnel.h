#include <exception>
#include <string>

// Thrown when the TUN device or its control socket cannot be created/configured.
class TunnelNotCreated : public std::exception {
private:
    std::string reason_;

public:
    explicit TunnelNotCreated(std::string reason);
    const char* what() const noexcept override;
};

// Resource manager for the TUN device.
// Movable, unique owner.
class Tunnel {
private:
    int fileDescriptor_;
    int controlSocket_;
    std::string name_;

public:
    explicit Tunnel(std::string name);
    ~Tunnel() noexcept;
    Tunnel(const Tunnel&) = delete;
    Tunnel& operator=(const Tunnel&) = delete;
    Tunnel(Tunnel&& other) noexcept;
    Tunnel& operator=(Tunnel&& other) noexcept;
    void closeDevice() noexcept;
    void up();
};