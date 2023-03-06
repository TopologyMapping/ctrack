import ip2asn
from sys import argv
import socket

i2a = ip2asn.IP2ASN("/home/elverton/ip2asn/ip2asn-v4.tsv")

# Define UDP socket parameters
UDP_IP = "0.0.0.0"  # listen on all available network interfaces
UDP_PORT = 5005

# Create UDP socket
sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
sock.bind((UDP_IP, UDP_PORT))

# Start daemon loop
while True:
    # Receive packet
    data, addr = sock.recvfrom(1024)
    ip_addr = data.decode()

    # Lookup ASN number for IP address
    try:
        as_number = i2a.lookup_address(ip_addr)["ASN"]
    except:
        as_number = "0"

    # Print IP address and ASN number
    response = str(as_number).encode()
    sock.sendto(response, addr)