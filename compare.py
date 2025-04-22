import subprocess
import sys

def run(mtu, pqc, dtls13, evenly):
    cmd = ("out/Default/peerconnection_unittests",
           "--gtest_filter=PeerConnectionEndToEndTest/" +
           "PeerConnectionEndToEndTest." + "CreateDataChannelAfterNegotiate/0",
           "--force-fieldtrials=WebRTC-ForceDtls13/" + dtls13 +
           "/WebRTC-EnableDtlsPqc/" + pqc + "/WebRTC-DtlsMtu/" + str(mtu) +
           "/WebRTC-DtlsSplitEvenly/" + evenly + "/")
    result = subprocess.run(cmd, capture_output=True, text=True, check=False)
    lines = result.stderr.split('\n')
    mtu_lines = [line for line in lines if line.startswith('MTU')]
    packets = 0
    if evenly == "Enabled":
        if (dtls13 == "Enabled"
                and len(mtu_lines) != 8) or (dtls13 == "Disabled"
                                             and len(mtu_lines) != 10):
            print("Mismatch in number of expected lines", len(mtu_lines),
                  ' '.join(cmd))
            sys.exit(1)
        """
        MTU IS 600 outgoing size 1. Individual boundary
          boundary 0->1425 (prefix=13, epoch=0) SUM: 1488 3 packets
        MTU P=497 P=497 P=494
        """
        for i in range(0, len(mtu_lines), 2):
            expected_packets = int(mtu_lines[i].split(' ')[-2])
            actual_packets = int(len(mtu_lines[i + 1].strip().split(' ')) - 1)
            if expected_packets != actual_packets:
                #print("FAILED", mtu, i, expected_packets, actual_packets)
                return False
            packets += actual_packets
    else:
        for i in range(0, len(mtu_lines)):
            actual_packets = int(len(mtu_lines[i].strip().split(' ')) - 1)
            packets += actual_packets

    return packets


for dtls13 in ["Disabled", "Enabled"]:
    for pqc in ["Enabled", "Disabled"]:
        if dtls13 == "Disabled" and pqc == "Enabled":
            continue  # makes no sense
        for mtu in range(256, 1400, 10):
            even_result = run(mtu,
                              pqc="Enabled",
                              dtls13="Enabled",
                              evenly="Enabled")
            greedy_result = run(mtu,
                                pqc="Enabled",
                                dtls13="Enabled",
                                evenly="Disabled")
            if even_result != greedy_result:
                print("Change in number of packets mtu=" + str(mtu),
                      "pqc=" + pqc, "dtls13=" + dtls13,
                      "Even=" + str(even_result),
                      "Greedy=" + str(greedy_result))
