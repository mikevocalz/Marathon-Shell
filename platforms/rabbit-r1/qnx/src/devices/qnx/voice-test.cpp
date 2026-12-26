#define R1_TEST_VOICE
#define R1_VOICE_PCM
#include <sys/socket.h>
#include <poll.h>
#include "VoicePort.h"
#include <cassert>
#include <cstdlib>
#include <termios.h>

int main() {
    const int master = posix_openpt(O_RDWR | O_NOCTTY | O_NONBLOCK);
    assert(master >= 0 && grantpt(master) == 0 && unlockpt(master) == 0);
    const int slave = open(ptsname(master), O_RDWR | O_NOCTTY | O_NONBLOCK);
    assert(slave >= 0);
    termios mode{};
    assert(tcgetattr(slave, &mode) == 0);
    cfmakeraw(&mode);
    assert(tcsetattr(slave, TCSANOW, &mode) == 0);
    int handset[2], radio[2];
    for (auto pair : {handset, radio})
        assert(socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, pair) == 0);
    VoicePort port(slave, handset[0], radio[0]);
    auto      verifyAudio = [&]() {
        assert(port.streaming());
        std::string up(1920, 'u'), down(1920, 'd');
        assert(write(handset[1], up.data(), up.size()) == 1920);
        assert(write(radio[1], down.data(), down.size()) == 1920);
        for (int fd : {radio[1], handset[1]}) {
            std::string got;
            while (got.size() < 1920) {
                struct pollfd p{fd, POLLIN, 0};
                assert(poll(&p, 1, 400) == 1);
                char buf[191];
                auto n = read(fd, buf, sizeof buf);
                assert(n > 0);
                got.append(buf, n);
            }
            assert(got == (fd == radio[1] ? up : down));
        }
    };
    long long now      = 0;
    auto      exchange = [&](const std::string &cmd, const std::string &reply) {
        std::string out;
        for (int i = 0; i < 100 && out.size() < cmd.size(); i++) {
            port.poll(++now);
            char buf[128];
            auto n = read(master, buf, sizeof buf);
            if (n > 0)
                out.append(buf, n);
            usleep(1000);
        }
        assert(out == cmd);
        for (auto ch : reply) {
            assert(write(master, &ch, 1) == 1);
            port.poll(++now);
        }
        usleep(1000);
        port.poll(++now);
    };
    auto registration = [&]() {
        exchange("AT+CPIN?\r", "+CPIN: READY\r\nOK\r\n");
        exchange("AT+CREG?\r", "+CREG: 0,5\r\nOK\r\n");
    };
    assert(!port.dial("2025550123"));
    exchange("AT+CPIN?\r", "+CPIN: SIM PIN\rOK\r");
    assert(port.state == VoicePort::NoService);
    now += 3100;
    registration();
    exchange("AT+CLCC\r", "OK\r");
    assert(port.state == VoicePort::Ready);
    for (const auto *n : {"911", "112", "12345\rATA", "#12345", "1234567890123456", "+12+456"})
        assert(!port.dial(n));
    assert(port.dial("+12025550123"));
    exchange("AT+CLCC\r", "OK\r");
    exchange("ATD+12025550123;\r", "OK\r");
    assert(port.state == VoicePort::Dialing);
    exchange("AT+CLCC\r", "+CLCC: 1,0,3,0,0\rOK\r");
    assert(port.state == VoicePort::Ringing);
    now += 600;
    exchange("AT+CLCC\r", "+CLCC: 1,0,0,0,0\rOK\r");
    assert(port.state == VoicePort::Active);
    verifyAudio();
    port.end();
    assert(!port.streaming());
    exchange("AT+CHUP\r", "OK\r");
    exchange("AT+CLCC\r", "OK\r");
    assert(port.state == VoicePort::Ready);
    now += 3100;
    registration();
    exchange("AT+CLCC\r", "+CLCC: 1,1,4,0,0\rOK\r");
    assert(port.state == VoicePort::Incoming);
    assert(!port.streaming());
    port.answer();
    exchange("ATA\r", "OK\r");
    exchange("AT+CLCC\r", "+CLCC: 1,1,0,0,0\rOK\r");
    assert(port.state == VoicePort::Active);
    verifyAudio();
    assert(write(master, "NO CARRIER\r", 11) == 11);
    for (int i = 0; i < 100 && port.streaming(); i++) {
        usleep(1000);
        port.poll(++now);
    }
    assert(!port.streaming() && port.state == VoicePort::Checking);
    now += 1600;
    registration();
    exchange("AT+CLCC\r", "+CLCC: 1,1,0,0,0\rOK\r");
    assert(!port.streaming() && port.state == VoicePort::Offline);
    VoiceAudio fault;
    assert(!fault.start(-1, dup(radio[0])));
    assert(fault.start(dup(handset[0]), dup(radio[0])));
    for (int i = 0; i < 150 && fault.active(); i++)
        usleep(10000);
    assert(!fault.active());
    fault.stop();
    for (int fd : {handset[0], handset[1], radio[0], radio[1]})
        close(fd);
    close(master);
    port.poll(++now);
    assert(port.state == VoicePort::Offline);
}
