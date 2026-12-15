
ADDRFILE=/tmp/task31.addr
PIDFILE=/tmp/task31.pid

BIGSIZE=65536

SEND_TIME=3

START_S=`date +%s`

# гасим сервер, оставшийся от прошлого запуска
if [ -f $PIDFILE ]; then
    OLDPID=`cat $PIDFILE`
    kill $OLDPID 2>/dev/null
    rm -f $PIDFILE
fi
rm -f $ADDRFILE


for n in 1 2 3; do
    sh ./make_big_file.sh big$n.txt $BIGSIZE client$n >/dev/null
done

./server > server_out.txt 2> server_err.txt &
SERVER_PID=$!
echo $SERVER_PID > $PIDFILE

i=0
while [ ! -s $ADDRFILE ] && [ $i -lt 5 ]; do
    sleep 1
    i=`expr $i + 1`
done

if [ ! -s $ADDRFILE ]; then
    echo "сервер не запустился"
    cat server_err.txt
    kill $SERVER_PID 2>/dev/null
    rm -f $PIDFILE
    exit 1
fi

echo "сервер запущен (pid $SERVER_PID), три клиента стартуют одновременно и шлют файлы..."

SEND_START_S=`date +%s`
./client -f big1.txt client1 $SEND_TIME > client1_out.txt 2> client1_err.txt &
C1=$!
./client -f big2.txt client2 $SEND_TIME > client2_out.txt 2> client2_err.txt &
C2=$!
./client -f big3.txt client3 $SEND_TIME > client3_out.txt 2> client3_err.txt &
C3=$!

# ждем полного завершения клиентов, чтобы весь текст дошел до сервера
wait $C1 $C2 $C3
SEND_END_S=`date +%s`
SEND_SEC=`expr $SEND_END_S - $SEND_START_S`

# даем серверу время дочитать и напечатать принятое (в замер передачи не входит)
sleep 1

# останавливаем сервер и убираем временные файлы
kill $SERVER_PID 2>/dev/null
wait $SERVER_PID 2>/dev/null
rm -f $PIDFILE
rm -f $ADDRFILE

echo
echo "=== отчёты клиентов ==="
for n in 1 2 3; do
    echo "--- client$n ---"
    cat client${n}_err.txt
done

echo
echo "=== проверка: сколько раз встретилась метка каждого клиента в выдаче сервера ==="
for n in 1 2 3; do
    TAGU=`echo "client$n" | tr 'a-z' 'A-Z'`
    B=`grep -c "=== TAG $TAGU BEGIN ===" server_out.txt`
    E=`grep -c "=== TAG $TAGU END ===" server_out.txt`
    echo "client$n: начало блока $B, конец блока $E"
done

echo
echo "=== первые строки выдачи сервера (server_out.txt) ==="
head -40 server_out.txt

echo
echo "полная выдача сервера: $PWD/server_out.txt"
echo "размер выдачи: `wc -c < server_out.txt` байт"

# время фазы передачи: от старта клиентов до их завершения (в секундах)
echo "время передачи (от старта клиентов до их завершения): $SEND_SEC с"

# полное время скрипта: включает генерацию файлов, запуск сервера, передачу и остановку
END_S=`date +%s`
ELAPSED_SEC=`expr $END_S - $START_S`
echo "полное время скрипта: $ELAPSED_SEC с"
