#include <linux/netlink.h>
#include <vector>
namespace utils::rtnetlink {
    void request(int controlSocket, nlmsghdr *request);
    void receive_datagram(int controlSocket, std::vector<std::byte> &buffer);
}