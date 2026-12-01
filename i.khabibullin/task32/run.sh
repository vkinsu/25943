

ADDRFILE=/tmp/task32.addr
PIDFILE=/tmp/task32.pid

if [ -f $PIDFILE ]; then
    OLDPID=`cat $PIDFILE`
    kill $OLDPID 2>/dev/null
    rm -f $PIDFILE
fi

rm -f $ADDRFILE

./server &
SERVER_PID=$!
echo $SERVER_PID > $PIDFILE

i=0
while [ ! -s $ADDRFILE ] && [ $i -lt 5 ]; do
    sleep 1
    i=`expr $i + 1`
done

if [ ! -s $ADDRFILE ]; then
    echo "сервер не запустился"
    kill $SERVER_PID 2>/dev/null
    rm -f $PIDFILE
    exit 1
fi

./client hello from client one &
C1=$!
./client second client here &
C2=$!
./client third client sends text &
C3=$!

wait $C1 $C2 $C3

sleep 1

# останавливаем сервер и убираем временные файлы
kill $SERVER_PID 2>/dev/null
wait $SERVER_PID 2>/dev/null
rm -f $PIDFILE
rm -f $ADDRFILE
