# inside.sh 1|2 - part_files and part_files2 of parts.sh, in the guest:
# LeptOS's files.
cd /mnt/leptos/tmp/share
is() { if [ "$2" = "$3" ]; then echo "PASS: in Linux: $1"; else echo "FAIL: in Linux: $1: [$2], not [$3]"; fi; }
if [ "$1" = 1 ]; then
echo "from linux" > new; chmod 640 new
is "append" "$(echo 1 > ap; echo 2 >> ap; tr '\n' ' ' < ap)" "1 2 "
head -c 2000000 /dev/urandom > big; md5sum < big > big.sum
is "2 MB" "$(md5sum < big)" "$(cat big.sum)"
mkdir many; for i in $(seq 300); do echo $i > many/file-number-$i; done
is "300 files" "$(ls many | wc -l) $(cat many/* | wc -l)" "300 300"
mv many many2; is "a folder renamed" "$(cat many2/file-number-7)" 7; mv many2 many
ln -s a rel; ln -s /mnt/leptos/tmp/share/a abs; is "links" "$(cat rel abs | tr '\n' ' ')$(readlink abs)" "leptos leptos /mnt/leptos/tmp/share/a"
rmdir . 2>/dev/null; rmdir sub; is "rmdir" "$(ls -d sub 2>&1)" "ls: sub: No such file or directory"
is "a full folder" "$(rmdir many 2>&1)" "rmdir: 'many': Directory not empty"
is "no such file" "$(cat none 2>&1)" "cat: can't open 'none': No such file or directory"
exec 3<> t; rm t; echo deleted >&3; is "deleted but open" "$(ls t 2>/dev/null; ls -A | grep -c linux-del; head -c 7 /proc/self/fd/3)" "0
deleted"; exec 3>&-
else
mkdir many; for i in $(seq 60); do echo $i > many/file-number-$i; done
# More files open than LeptOS allows a program.
n=10; while [ $n -lt 50 ]; do eval "exec $n> many/open-$n"; n=$((n + 1)); done
n=10; while [ $n -lt 50 ]; do eval "echo a$n >&$n"; n=$((n + 1)); done
n=10; while [ $n -lt 50 ]; do eval "echo b$n >&$n; exec $n>&-"; n=$((n + 1)); done
is "40 files open at once" "$(cat many/open-* | wc -l) $(tr '\n' ' ' < many/open-33)" "80 a33 b33 "; rm many/open-*
(umask 333; echo ro > ro); is "written, then only to be read" "$(cat ro)" ro
is "sizes" "$(truncate -s 5 big2; stat -c %s big2; truncate -s 0 big2; stat -c %s big2)" "5
0"
touch -d "2020-01-02 03:04:05" big2; is "times" "$(date -r big2 +%Y%m%d)" 20200102
cp /bin/busybox busybox; is "a program run from there" "$(./busybox echo run)" run
is "tar" "$(tar -cf x.tar many a && mkdir x && tar -xf x.tar -C x && diff -r many x/many && echo same)" same; rm -r x
is "statfs" "$(df . | tail -1 | awk '{print ($2 > 0)}')" 1
is "find" "$(find . -name 'file-number-*' | wc -l)" 60
is "fsync, locks" "$(sync a && flock a echo ok)" ok
is "not a device" "$(head -c 1 /mnt/leptos/dev/zero 2>&1 | grep -c denied)" 1
fi
echo "end of it"
