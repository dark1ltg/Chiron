shot tab="0":
    tools/shot --tab {{ tab }} --out /tmp/reprise.png

demo:
    tools/shot --tab 0 --key-gap 1000 --fps 10 --size 640x360 --settle 2000 \
      --warmup 15000 --gif docs/demo.gif \
      --keys "Right Right Right E Wait Wait Wait PgDown Wait Wait Right Right Down I Wait Wait"

sample:
    tools/sample run

sounds:
    tools/sounds final

splash:
    tools/install-splash
