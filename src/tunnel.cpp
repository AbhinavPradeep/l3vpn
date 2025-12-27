#include "tunnel.h"
#include "util.h"
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <net/if.h>
#include <linux/if.h>
#include <linux/if_tun.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <string>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <unistd.h>

TunnelNotCreated::TunnelNotCreated(std::string reason) : reason_(reason) {};

const char *TunnelNotCreated::what() const noexcept { return reason_.c_str(); }

// Constructor: create a TUN device with name Name
Tunnel::Tunnel(std::string name)
    : fileDescriptor_(-1), controlSocket_(-1), name_(name) {
  // Create a zeroed out ifreq struct
  struct ifreq ifr{};
  fileDescriptor_ = open("/dev/net/tun", O_RDWR);
  if (fileDescriptor_ < 0) {
    throw TunnelNotCreated("Could not open TUN device.");
  }
  // Set TUN flag and name
  ifr.ifr_flags = IFF_TUN;
  size_t size = name.size();
  if (0 < size && size < IFNAMSIZ) {
    std::strncpy(ifr.ifr_name, name.c_str(), size);
  } else {
    close(fileDescriptor_);
    throw TunnelNotCreated("Not a valid name.");
  }
  // Pass into ioctl
  if (ioctl(fileDescriptor_, TUNSETIFF, &ifr) < 0) {
    // So that close could not change errno.
    TunnelNotCreated exception("Failed ioctl with errno: " +
                               std::to_string(errno));
    close(fileDescriptor_);
    throw exception;
  }
  // Create a control socket to dynamically configure the TUN
  controlSocket_ = socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC, NETLINK_ROUTE);
  if (controlSocket_ < 0) {
    TunnelNotCreated exception(
        "Could not create a control socket with error: " +
        std::to_string(errno));
    close(fileDescriptor_);
    throw exception;
  }
  // Bind the socket
  // Below zero-initializes, and therefore nl_pid = 0 and kernel gives us a pid
  sockaddr_nl netlinkAddress{};
  netlinkAddress.nl_family = AF_NETLINK;
  // bind reads a generic sockaddr and then decides type based on sa_family_t.
  sockaddr *asGenericAddress = reinterpret_cast<sockaddr *>(&netlinkAddress);
  if (bind(controlSocket_, asGenericAddress, sizeof(netlinkAddress)) < 0) {
    TunnelNotCreated exception("Could not bind control socket with error: " +
                               std::to_string(errno));
    close(fileDescriptor_);
    close(controlSocket_);
    throw exception;
  }
}
// Destructor
Tunnel::~Tunnel() noexcept { closeDevice(); };
// Move constructor: take ownership of other's
// resources and invalidate other
Tunnel::Tunnel(Tunnel &&other) noexcept
    : fileDescriptor_(other.fileDescriptor_),
      controlSocket_(other.controlSocket_), name_(other.name_) {
  other.fileDescriptor_ = -1;
  other.controlSocket_ = -1;
}
// Move assignment: release all our resources, then take ownership
// of other's resources and invalidate other
Tunnel &Tunnel::operator=(Tunnel &&other) noexcept {
  if (this != &other) {
    closeDevice();
    fileDescriptor_ = other.fileDescriptor_;
    controlSocket_ = other.controlSocket_;
    name_ = other.name_;
    other.fileDescriptor_ = -1;
    other.controlSocket_ = -1;
  }
  return *this;
}

void Tunnel::closeDevice() noexcept {
  if (fileDescriptor_ != -1) {
    // We own a valid TUN device, and we must close it
    close(fileDescriptor_);
    fileDescriptor_ = -1;
  } // Else, no valid TUN device, we dont need to do anything.
  if (controlSocket_ != -1) {
    // We own a valid control socket, and we must close it
    close(controlSocket_);
    controlSocket_ = -1;
  } // Else, no valid control socket, we dont need to do anything.
}

void Tunnel::up() {
  // Convert name to ifindex
  unsigned int ifindex = if_nametoindex(name_.c_str());

  // We want to pass in [nlmsghdr][ifinfomsg] so define and initialize:
  struct {
    nlmsghdr header;
    ifinfomsg payload;
  } request{};

  request.header.nlmsg_len = NLMSG_LENGTH(sizeof(ifinfomsg));
  request.header.nlmsg_type = RTM_NEWLINK;

  request.payload.ifi_index = ifindex;
  request.payload.ifi_flags = IFF_UP;
  request.payload.ifi_change = IFF_UP;

  utils::rtnetlink::request(controlSocket_, &request.header);
}