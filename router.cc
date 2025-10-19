#include <omnetpp.h>
#include <map>
#include <sstream>
#include "helpers.h"

using namespace omnetpp;

class Router : public cSimpleModule {
  private:
    // routes "dst:gateIndex,dst:gateIndex,..."
    std::map<int,int> route;
    double    lossProb = 0.0;
    simtime_t jitter   = SimTime(0);   // <-- was `0s`, now SimTime(0)

  protected:
    virtual void initialize() override {
        // parse "routes" parameter
        const char* r = par("routes");
        if (r && *r) {
            std::stringstream ss(r);
            std::string item;
            while (std::getline(ss, item, ',')) {
                int dst, g;
                if (sscanf(item.c_str(), "%d:%d", &dst, &g) == 2) {
                    route[dst] = g;
                }
            }
        }

        lossProb = par("lossProb").doubleValue();
        jitter   = par("jitter");           // @unit(s) in NED/ini
    }

    virtual void handleMessage(cMessage *msg) override {
        // simulate loss
        if (uniform(0, 1) < lossProb) {
            EV_WARN << "Router DROP kind=" << msg->getKind()
                    << " dst=" << (msg->hasPar("dst") ? msg->par("dst").longValue() : -1)
                    << "\n";
            delete msg;
            return;
        }

        // lookup route
        int dst = msg->hasPar("dst") ? (int)msg->par("dst").longValue() : -1;
        auto it = route.find(dst);
        if (it == route.end()) {
            EV_WARN << "Router no route to dst=" << dst << " -> drop\n";
            delete msg;
            return;
        }
        int gateIndex = it->second;

        // optional jitter delay: uniform in [0, jitter]
        if (jitter > SIMTIME_ZERO) {
            simtime_t d = jitter * uniform(0, 1);   // simtime_t-safe
            sendDelayed(msg, d, "pppg$o", gateIndex);
        } else {
            send(msg, "pppg$o", gateIndex);
        }
    }
};

Define_Module(Router);
