#!/usr/bin/env bash
# Exercise the X11 capture and lossless segment-joining commands without Qt.
set -euo pipefail
command -v ffmpeg >/dev/null || exit 77
command -v ffprobe >/dev/null || exit 77
[[ -n ${DISPLAY:-} ]] || exit 77
encoders=$(ffmpeg -hide_banner -encoders 2>/dev/null)
devices=$(ffmpeg -hide_banner -devices 2>/dev/null)
[[ $encoders == *libx264* && $encoders == *libvpx-vp9* && $devices == *x11grab* ]] || exit 77
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
for format in mp4 mkv webm avi; do
  dir=$root/$format; mkdir "$dir"
  codec=(-c:v libx264 -crf 23 -preset veryfast)
  if [[ $format == webm ]]; then codec=(-c:v libvpx-vp9 -crf 23 -b:v 0 -deadline realtime -cpu-used 6); fi
  for part in 0001 0002; do
    # Same capture arguments as the GUI, plus a short test-only limit.
    ffmpeg -hide_banner -loglevel error -n -nostdin -nostats -progress pipe:1 \
      -thread_queue_size 256 -f x11grab -draw_mouse 1 -video_size 320x240 \
      -framerate 15 -i "$DISPLAY+0,0" -map 0:v:0 \
      -vf 'pad=ceil(iw/2)*2:ceil(ih/2)*2' -pix_fmt yuv420p "${codec[@]}" \
      -t 0.5 -f matroska "$dir/part-$part.mkv" > "$dir/progress-$part"
    grep -q '^progress=end' "$dir/progress-$part"
  done
  printf "file 'part-0001.mkv'\nfile 'part-0002.mkv'\n" > "$dir/segments.txt"
  extra=(); [[ $format != mp4 ]] || extra=(-movflags +faststart)
  ffmpeg -hide_banner -loglevel error -n -nostdin -f concat -safe 1 -i "$dir/segments.txt" \
    -map 0:v:0 -map '0:a:0?' -c copy "${extra[@]}" "$dir/final.$format"
  ffprobe -v error -select_streams v:0 -show_entries stream=codec_name,width,height -of csv=p=0 "$dir/final.$format"
  ffmpeg -v error -i "$dir/final.$format" -f null -
  echo "PASS: $format"
done
