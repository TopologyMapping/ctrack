sudo kill -9 $(ps aux | grep ctrack  | awk '{print $2}')
sudo kill -9 $(ps aux | grep scamper | awk '{print $2}')
sudo kill -9 $(ps aux | grep dtrack.sh | awk '{print $2}')
