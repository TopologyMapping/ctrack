sudo pip3 install ip2asn
sudo pip3 install scamper-pywarts
sudo cp ip2asn_daemon.py /bin/
sudo chmod +x /bin/ip2asn_daemon.py
sudo cp ip2asn-daemon.service /etc/systemd/system/
sudo mkdir -p /data
sudo cp ip2asn-v4.tsv /data/
sudo systemctl daemon-reload
sudo systemctl enable ip2asn-daemon.service
sudo systemctl start ip2asn-daemon.service
sudo systemctl status ip2asn-daemon.service
