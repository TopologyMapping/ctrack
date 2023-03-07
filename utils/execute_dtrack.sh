#!/bin/sh
PROBING_RATE=$1
FROM_TTL=$2
INTERFACE=$3
SCAMPER_PORT=$4
ICMPID=$5
DSTCNT=$6
IP2AS_PORT=5005

SCAMPER_PATH=/home/elverton/scamper-cvs-20211212a/scamper/scamper
OUTPUTDIR=/home/elverton/remap_project/run/output/${INTERFACE}_${PROBING_RATE}_local/
DTRACKDIR=/home/elverton/remap_project/ctrack_dev/
DSTDIR=/home/elverton/remap_project/run/data/

echo $DSTDIR

sudo rm -r temp_${INTERFACE}
mkdir -p temp_${INTERFACE}
cd temp_${INTERFACE}

sudo ${SCAMPER_PATH} -P ${SCAMPER_PORT} -p ${PROBING_RATE} &

# Dtrack
sudo rm /tmp/ctrack.lock.${ICMPID}
sudo rm -r ${OUTPUTDIR}/
mkdir -p ${OUTPUTDIR}

echo ${SCAMPER_PATH}
#sudo tshark -i eno1 -f icmp -w ${OUTPUTDIR}/experiment_$1_$2.pcap &

# Dtrack
echo "Initializing DTrack 2023"
# # -L budget-control and per-ho
sudo ${DTRACKDIR}/src/ctrack -d ${DSTDIR}/dsts_${INTERFACE}_${DSTCNT} -i ${INTERFACE} -l ${PROBING_RATE}\
         -L \
         -m 15 \
         -M 600 \
         -s ${DTRACKDIR}/data/dmap.t1.m1000.a6.d2419200.k604800.c200000.w86400.n10.cnt1800.preproc \
         -S 1800 \
         -p ${SCAMPER_PATH} \
	     -o ${OUTPUTDIR} \
         -R 300 \
         -P \
	     -G \
         -T 1\
         -I 1\
         -F \
         -Z ${FROM_TTL}\
         -U 1\
         -K ${SCAMPER_PORT}\
         -f /tmp/ctrack.lock.${ICMPID}\
         -x ${ICMPID}\
	     -N ${IP2AS_PORT}

## Scamper
#echo "Initializing Scamper"
#while :
#do
#    DATE=$(date +"%Y%m%d%H%M%S")
#    sudo $SCAMPER_PATH\
#        -f ${DSTDIR}/dsts_${INTERFACE}_${DSTCNT}\
#        -p ${PROBING_RATE}\
#        -o ${OUTPUTDIR}/scamper.${DATE}\
#        -O warts\
#        -c "tracelb -P icmp-echo -f ${FROM_TTL}"
#done&

