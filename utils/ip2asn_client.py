import socket

# Define UDP socket parameters
UDP_IP = "127.0.0.1"
UDP_PORT = 5005

# Create UDP socket
sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)

# Send IP address as UDP packet
x = 1
while(x < 255):
    
    ip_addr = "8.8.8." +str(x)
    sock.sendto(ip_addr.encode(), (UDP_IP, UDP_PORT))

    # Receive ASN number as UDP packet
    data, addr = sock.recvfrom(1024)
    as_number = data.decode()

    # Print IP address and ASN number
    print("IP address:", ip_addr)
    print("ASN number:", as_number)

    x += 1
