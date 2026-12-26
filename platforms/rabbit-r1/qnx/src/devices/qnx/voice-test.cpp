#define R1_TEST_VOICE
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
    VoicePort port(slave);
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
    port.end();
    exchange("AT+CHUP\r", "OK\r");
    exchange("AT+CLCC\r", "OK\r");
    assert(port.state == VoicePort::Ready);
    now += 3100;
    registration();
    exchange("AT+CLCC\r", "+CLCC: 1,1,4,0,0\rOK\r");
    assert(port.state == VoicePort::Incoming);
    port.answer();
    exchange("ATA\r", "OK\r");
    exchange("AT+CLCC\r", "+CLCC: 1,1,0,0,0\rOK\r");
    assert(port.state == VoicePort::Active);
    close(master);
    port.poll(++now);
    assert(port.state == VoicePort::Offline);
}
