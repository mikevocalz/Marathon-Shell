#!/bin/sh
# Generates the test media: a clip that is red for 3 s and then blue, the same
# as HLS, and an HLS master with two pictures and the sound stored apart.
set -eu
mkdir -p "$1/hls" "$1/split"
cd "$1"
ff() { ffmpeg -nostdin -loglevel error -y "$@"; }
ff -f lavfi -i "color=red:s=640x360:r=25:d=3[a];color=blue:s=640x360:r=25:d=3[b];[a][b]concat" \
	-f lavfi -i "sine=440:d=6,volume=4" -c:v libx264 -preset ultrafast -g 25 -pix_fmt yuv420p -c:a aac -movflags +faststart clip.mp4
ff -i clip.mp4 -c copy -hls_time 1 -hls_playlist_type vod -hls_segment_type fmp4 hls/360.m3u8
ff -f lavfi -i "color=red:s=640x360:r=25:d=4" -f lavfi -i "color=lime:s=1280x720:r=25:d=4" -f lavfi -i "sine=440:d=4,volume=4" \
	-map 0:v -map 1:v -map 2:a -c:v libx264 -preset ultrafast -g 25 -pix_fmt yuv420p -b:v:0 300k -b:v:1 900k -c:a aac \
	-hls_time 1 -hls_playlist_type vod -master_pl_name master.m3u8 \
	-var_stream_map "v:0,agroup:s v:1,agroup:s a:0,agroup:s" split/%v.m3u8
echo '{"name":"L’Extracteur"}' >feed.json
dd if=/dev/zero of=large.bin bs=1M count=6 2>/dev/null
