#include "sway.hpp"

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>

namespace {

std::string socketPath() {
    if (const char* path = std::getenv("SWAYSOCK")) return path;
    // Not set over SSH: take the socket of the running sway.
    const char* runtime = std::getenv("XDG_RUNTIME_DIR");
    std::error_code error;
    for (std::filesystem::directory_iterator it(runtime ? runtime : "", error), end;
         !error && it != end; it.increment(error)) {
        const std::string name = it->path().filename().string();
        if (name.starts_with("sway-ipc.") && name.ends_with(".sock")) return it->path().string();
    }
    return "";
}

bool readAll(int fd, char* data, std::size_t size) {
    while (size > 0) {
        const ssize_t n = recv(fd, data, size, 0);
        if (n <= 0) return false;
        data += n;
        size -= static_cast<std::size_t>(n);
    }
    return true;
}

// The window tree as JSON (i3 IPC message GET_TREE).
std::string tree() {
    const std::string path = socketPath();
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    if (path.empty() || path.size() >= sizeof(address.sun_path)) return "";
    std::memcpy(address.sun_path, path.c_str(), path.size() + 1);

    const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return "";
    const timeval timeout{1, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    char header[14] = "i3-ipc";  // magic, payload length, message type
    const std::uint32_t length = 0, type = 4;
    std::memcpy(header + 6, &length, 4);
    std::memcpy(header + 10, &type, 4);

    std::string reply;
    std::uint32_t size = 0;
    if (connect(fd, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0 &&
        send(fd, header, sizeof(header), MSG_NOSIGNAL) == sizeof(header) &&
        readAll(fd, header, sizeof(header))) {
        std::memcpy(&size, header + 6, 4);
        if (size < 16u * 1024 * 1024) {
            reply.resize(size);
            if (!readAll(fd, reply.data(), size)) reply.clear();
        }
    }
    close(fd);
    return reply;
}

}  // namespace

bool swayHasWindows(const std::vector<std::string>& titles) {
    if (titles.empty()) return false;
    const std::string json = tree();
    for (const std::string& title : titles) {
        if (json.find("\"name\": \"" + title + "\"") == std::string::npos) return false;
    }
    return true;
}
