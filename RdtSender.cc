#include <omnetpp.h>
#include "helpers.h"
using namespace omnetpp;

class RdtSender : public cSimpleModule {
  private:
    // --- params ---
    int         addr = 1;
    int         peerAddr = 2;
    std::string mode = "SAW";   // "SAW" | "GBN"
    int         windowSize = 1; // SAW=1
    int         maxSeq = 1024;
    int         numPackets = 10;
    int         payloadBytes = 1000;
    simtime_t   timeout = 1.0;  // base RTO
    simtime_t   startAt = 0.1;

    // --- SAW state ---
    int   saw_seq = 0;          // 0/1
    bool  saw_waiting = false;

    // --- GBN state ---
    int   base = 0;             // first unacked
    int   nextSeqNum = 0;       // next free seq

    // --- shared ---
    int       nextToSend = 0;   // data index (0..numPackets-1)
    cMessage* timer = nullptr;  // base timer

    // stats
    long txData = 0;
    long rxAck  = 0;
    long retransmissions = 0;

    // signals (optional graphs)
    simsignal_t sigWinOcc;
    simsignal_t sigRetx;
    simsignal_t sigAcked;

  protected:
    virtual void initialize() override;
    virtual void handleMessage(cMessage *msg) override;
    virtual void finish() override;

    // helpers
    void appKick();
    void trySendNext();
    void handleAck(int ack);
    void gbnRetransmitAll();

    inline int spanInFlight() const {
        return (nextSeqNum - base + maxSeq) % maxSeq; // #pkts in flight
    }
    inline bool inFlight(int s) const {
        int span = spanInFlight();
        return ((s - base + maxSeq) % maxSeq) < span;
    }

  public:
    virtual ~RdtSender() override {
        cancelAndDelete(timer);
    }
};

Define_Module(RdtSender);

void RdtSender::initialize() {
    addr         = par("address");
    peerAddr     = par("peerAddress");
    mode         = par("mode").stdstringValue();   // "SAW" | "GBN"
    windowSize   = par("windowSize");
    maxSeq       = par("maxSeq");
    numPackets   = par("numPackets");
    payloadBytes = par("payloadBytes");
    timeout      = par("timeout");
    startAt      = par("startAt");

    timer = new cMessage("rdtTimeout");

    sigWinOcc = registerSignal("windowOccupancy");
    sigRetx   = registerSignal("retransmissions");
    sigAcked  = registerSignal("acked");

    scheduleAt(simTime() + startAt, new cMessage("appStart"));

    EV_WARN << "[INIT] mode=" << mode
            << " W=" << windowSize
            << " numPackets=" << numPackets
            << " timeout=" << timeout
            << " startAt=" << startAt
            << " at t=" << simTime() << endl;
}

void RdtSender::appKick() {
    // Fill window (GBN) or send one (SAW)
    trySendNext();
}

void RdtSender::trySendNext() {
    if (nextToSend >= numPackets) return;

    if (mode == "SAW") {
        if (saw_waiting) return; // wait for ACK

        auto *m = mk("RDT_DATA", RDT_DATA, addr, peerAddr);
        m->addPar("seq").setLongValue(saw_seq);
        m->addPar("index").setLongValue(nextToSend);
        m->addPar("payloadBytes").setLongValue(payloadBytes);

        EV_INFO << "[SAW][SEND] seq=" << saw_seq
                << " idx=" << nextToSend
                << " t=" << simTime() << endl;

        send(m, "ppp$o"); txData++;

        cancelEvent(timer);
        scheduleAt(simTime() + timeout, timer);
        saw_waiting = true;
        return;
    }

    // -------- GBN --------
    EV_INFO << "[GBN] trySendNext: base=" << base
            << " nextSeqNum=" << nextSeqNum
            << " span=" << spanInFlight()
            << " W=" << windowSize
            << " nextToSend=" << nextToSend << "/" << numPackets
            << " t=" << simTime() << endl;

    while (spanInFlight() < windowSize && nextToSend < numPackets) {
        int s = nextSeqNum;

        EV_INFO << "[GBN][SEND]  seq=" << s
                << " idx=" << nextToSend
                << " base=" << base
                << " nextSeqNum=" << nextSeqNum
                << " span=" << spanInFlight()
                << " W=" << windowSize
                << " t=" << simTime() << endl;

        auto *m = mk("RDT_DATA", RDT_DATA, addr, peerAddr);
        m->addPar("seq").setLongValue(s);
        m->addPar("index").setLongValue(nextToSend);
        m->addPar("payloadBytes").setLongValue(payloadBytes);
        send(m, "ppp$o"); txData++;

        if (base == nextSeqNum) { // first in window
            cancelEvent(timer);
            scheduleAt(simTime() + timeout, timer); // start timer for base
        }
        nextSeqNum = (nextSeqNum + 1) % maxSeq;
        nextToSend++;

        emit(sigWinOcc, spanInFlight());
    }
}

void RdtSender::handleAck(int ack) {
    if (mode == "SAW") {
        if (saw_waiting && ack == saw_seq) {
            EV_INFO << "[SAW][ACK]   seq=" << ack
                    << " ok, nextToSend->" << (nextToSend+1)
                    << " t=" << simTime() << endl;

            rxAck++;
            saw_waiting = false;
            cancelEvent(timer);
            saw_seq ^= 1;
            nextToSend++;
            emit(sigAcked, 1);

            // সব পাঠানো/ACK হলে থামাও
            if (nextToSend >= numPackets) {
                EV_INFO << "[DONE/SAW] All packets delivered at t="
                        << simTime() << endl;
                endSimulation();
                return;
            }

            if (nextToSend < numPackets)
                scheduleAt(simTime(), new cMessage("appNext"));
        }
        return;
    }

    // -------- GBN cumulative ACK --------
    if (inFlight(ack)) {
        int oldBase = base;
        int oldSpan = spanInFlight();

        base = (ack + 1) % maxSeq;            // slide window
        rxAck += (oldSpan - spanInFlight());  // rough acked count

        EV_INFO << "[GBN][ACK]   cumAck=" << ack
                << " base:" << oldBase << "->" << base
                << " spanNow=" << spanInFlight()
                << " nextSeqNum=" << nextSeqNum
                << " t=" << simTime() << endl;

        if (base == nextSeqNum) {
            cancelEvent(timer);               // nothing in flight
        } else {
            cancelEvent(timer);
            scheduleAt(simTime() + timeout, timer); // restart for new base
        }

        emit(sigWinOcc, spanInFlight());

        // send more if data left
        if (nextToSend < numPackets)
            scheduleAt(simTime(), new cMessage("appNext"));

        // সব পাঠানো/ACK হলে থামাও
        if (base == nextSeqNum && nextToSend >= numPackets) {
            EV_INFO << "[DONE/GBN] All packets delivered & ACKed at t="
                    << simTime() << endl;
            cancelEvent(timer);
            endSimulation();
        }
    } else {
        EV_INFO << "[GBN][ACK]   dup/old ack=" << ack
                << " (ignored) base=" << base
                << " nextSeqNum=" << nextSeqNum
                << " t=" << simTime() << endl;
    }
}

void RdtSender::gbnRetransmitAll() {
    // resend all packets in-flight: [base .. nextSeqNum-1] (mod maxSeq)
    EV_WARN << "[GBN][TIMEOUT] base=" << base
            << " nextSeq=" << nextSeqNum
            << " -> RETX all in-flight at t=" << simTime() << endl;

    int s = base;
    while (s != nextSeqNum) {
        auto *m = mk("RDT_DATA(RETX)", RDT_DATA, addr, peerAddr);
        m->addPar("seq").setLongValue(s);
        m->addPar("payloadBytes").setLongValue(payloadBytes);
        send(m, "ppp$o");
        txData++;
        retransmissions++;

        EV_INFO << "[GBN][RETX]  seq=" << s
                << " base=" << base
                << " nextSeq=" << nextSeqNum
                << " t=" << simTime() << endl;

        s = (s + 1) % maxSeq;
    }
    emit(sigRetx, 1);
    cancelEvent(timer);
    scheduleAt(simTime() + timeout, timer);
}

void RdtSender::handleMessage(cMessage *msg) {
    if (msg->isSelfMessage()) {
        if (msg == timer) {
            if (mode == "SAW") {
                EV_WARN << "[SAW][TIMEOUT] seq=" << saw_seq
                        << " -> RETX at t=" << simTime() << endl;

                auto *m = mk("RDT_DATA(RETX)", RDT_DATA, addr, peerAddr);
                m->addPar("seq").setLongValue(saw_seq);
                m->addPar("payloadBytes").setLongValue(payloadBytes);

                EV_INFO << "[SAW][RETX]  seq=" << saw_seq
                        << " idx=" << nextToSend
                        << " t=" << simTime() << endl;

                send(m, "ppp$o"); txData++; retransmissions++;
                emit(sigRetx, 1);
                cancelEvent(timer);
                scheduleAt(simTime() + timeout, timer);
            } else {
                gbnRetransmitAll();
            }
            return;
        }
        // appStart / appNext
        delete msg;
        appKick();
        return;
    }

    // incoming messages (ACK)
    if (msg->getKind() == RDT_ACK) {
        int ack = msg->par("seq").longValue();
        handleAck(ack);
        delete msg;
        return;
    }

    EV_WARN << "Sender received unexpected kind=" << msg->getKind() << "\n";
    delete msg;
}

void RdtSender::finish() {
    recordScalar("txData", txData);
    recordScalar("rxAck", rxAck);
    recordScalar("retransmissions", retransmissions);
}
