You can install DTrack's utils by running 

```
chmod +x install.sh
sudo ./install.sh
```

Description:

- ip2asn-*: daemon that receives an IP address (UDP packet) and returns its AS number using Python's ip2asn lib. To check if it is working, you can run `python3 ip2asn_client.py`. It will run a test for 8.8.8.8 and should return AS number 15169. (optional)

- sc_json2dtrack: script to convert the Scamper's json format to Dtrack's format. (mandatory)

- execute_dtrack.sh: script to help make easier to run dtrack. You will need to configure it with your our information.

