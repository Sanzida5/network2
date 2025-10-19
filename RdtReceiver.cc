#include <omnetpp.h>
#include "helpers.h"
using namespace omnetpp;

class RdtReceiver : public cSimpleModule {
  private:
    int    addr = 2;
    std::string mode = "SAW";
    int    maxSeq = 1024;

    // SAW
    int expectedSaw = 0; // 0/1

    // GBN
    int expected = 0;

    // stats
    long delivered = 0;

  protected:
    virtual void initialize() override {
        addr   = par("address");
        mode   = par("mode").stdstringValue();
        maxSeq = par("maxSeq");
        EV_WARN << "[RX INIT] mode=" << mode << " addr=" << addr << endl;
    }

    virtual void handleMessage(cMessage *msg) override {
        if (msg->getKind() != RDT_DATA) {
            EV_WARN << "Receiver unexpected kind=" << msg->getKind() << "\n";
            delete msg; return;
        }
        long src = SRC(msg);
        int  s   = msg->par("seq").longValue();

        if (mode == "SAW") {
            if (s == expectedSaw) {
                delivered++;
                expectedSaw ^= 1;
            } else {
                // duplicate/out-of-order ignored, but still ACK last accepted (s^1)
            }
            auto *ack = mk("RDT_ACK", RDT_ACK, addr, src);
            ack->addPar("seq").setLongValue(s); // SAW: ack exactly that seq
            send(ack, "ppp$o");
            delete msg; return;
        }

        // ---- GBN ----
        if (s == expected) {
            delivered++;
            expected = (expected + 1) % maxSeq;
        } else {
            // discard, do nothing to state
        }
        // cumulative ack = expected-1 (last in-order)
        int ackSeq = (expected - 1 + maxSeq) % maxSeq;
        auto *ack = mk("RDT_ACK", RDT_ACK, addr, src);
        ack->addPar("seq").setLongValue(ackSeq);
        send(ack, "ppp$o");
        delete msg;
    }
    virtual void finish() override {
        recordScalar("delivered", delivered);
    }
};
Define_Module(RdtReceiver);
