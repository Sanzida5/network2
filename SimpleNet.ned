package rdtproj;

simple RdtSender {
    parameters:
        int address;
        int peerAddress;
        string mode = default("SAW");   // "SAW" | "GBN"
        int windowSize = default(1);
        int maxSeq = default(1024);
        int numPackets = default(10);
        int payloadBytes = default(1000);
        double timeout @unit(s) = default(1s);
        double startAt @unit(s) = default(0.1s);

        // --- declare signals so C++ emit() is allowed ---
        @signal[windowOccupancy](type=int);
        @signal[retransmissions](type=int);
        @signal[acked](type=int);

        // (Optional) record them as vectors/scalars:
        @statistic[windowOccupancy](source=windowOccupancy; record=vector);
        @statistic[retransmissions](source=retransmissions; record=vector,count);
        @statistic[acked](source=acked; record=vector,count);

    gates:
        inout ppp;
}

simple RdtReceiver {
    parameters:
        int address;
        string mode = default("SAW");
        int maxSeq = default(1024);
    gates:
        inout ppp;
}

simple Router {
    parameters:
        int numPorts = default(2);
        string routes = default("");
        double lossProb = default(0);
        double jitter @unit(s) = default(0s);
    gates:
        inout pppg[numPorts];
}

network SimpleNet {
    submodules:
        s: RdtSender {
            parameters:
                address = 1;
                peerAddress = 2;
                numPackets = 8;
                payloadBytes = 800;
                timeout = 1s;
        }
        r: RdtReceiver {
            parameters:
                address = 2;
        }
        rt: Router {
            parameters:
                numPorts = 2;
                routes = "1:0,2:1";
                lossProb = 0.1;
        }

    connections:
        s.ppp$o      --> rt.pppg$i[0];
        rt.pppg$o[0] --> s.ppp$i;

        r.ppp$o      --> rt.pppg$i[1];
        rt.pppg$o[1] --> r.ppp$i;
}
