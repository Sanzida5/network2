#pragma once
#include <omnetpp.h>

// ===== Common message kinds =====
#define RDT_DATA        101
#define RDT_ACK         102

// (Optional: if you run DNS/HTTP background flows; harmless if unused)
#define DNS_QUERY       201
#define DNS_RESPONSE    202
#define HTTP_GET        301
#define HTTP_RESPONSE   302

// ----- Convenience helpers: set src/dst as parameters on a cMessage -----
inline omnetpp::cMessage* mk(const char* name, int kind, long src, long dst) {
    auto *m = new omnetpp::cMessage(name, kind);
    m->addPar("src").setLongValue(src);
    m->addPar("dst").setLongValue(dst);
    return m;
}
inline long SRC(omnetpp::cMessage *m) { return m->par("src").longValue(); }
inline long DST(omnetpp::cMessage *m) { return m->par("dst").longValue(); }
