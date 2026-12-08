#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")"

task_dir="$(basename "$PWD")"
if [[ "$task_dir" == task* ]]; then
    export SOCKET_PATH="/tmp/${task_dir}_larionova_socket"
else
    export SOCKET_PATH="/tmp/task${task_dir}_larionova_socket"
fi

server_pid=""
client_a_pid=""
client_b_pid=""

# завершение всех фоновых процессов и удаление сокета при выходе из скрипта
cleanup() {
    for pid in "$client_a_pid" "$client_b_pid" "$server_pid"; do
        if [[ -n "$pid" ]] && kill -0 "$pid" 2>/dev/null; then
            kill "$pid" 2>/dev/null || true
            wait "$pid" 2>/dev/null || true
        fi
    done
    rm -f "$SOCKET_PATH"
}

trap cleanup EXIT INT TERM

# удаление оставшегося файла сокета от предыдущего запуска
rm -f "$SOCKET_PATH"

# пересборка проекта
make

# запуск сервера в фоне
./server &
server_pid=$!

# ожидание создания файла сокета сервером (без использования seq)
i=0
while [[ $i -lt 30 ]]; do
    if [[ -S "$SOCKET_PATH" ]]; then
        break
    fi
    sleep 0.05
    i=$((i + 1))
done

if [[ ! -S "$SOCKET_PATH" ]]; then
    echo "ошибка: сервер не создал сокет $SOCKET_PATH" >&2
    exit 1
fi

# функция генерации случайных строк из заданного символа на чистом bash
generate_messages() {
    local ch="$1"
    local count="$2"
    local n=0

    while [[ $n -lt $count ]]; do
        local len=$((5 + RANDOM % 35))
        local line=""
        local j=0
        while [[ $j -lt $len ]]; do
            line="${line}${ch}"
            j=$((j + 1))
        done
        printf "%s\n" "$line"
        sleep "0.0$((1 + RANDOM % 3))"
        n=$((n + 1))
    done
}

# запуск первого клиента, отправляющего последовательности из 'a'
generate_messages "a" 25 | ./client &
client_a_pid=$!

# запуск второго клиента, отправляющего последовательности из 'b'
generate_messages "b" 25 | ./client &
client_b_pid=$!

# ожидание завершения обоих клиентов
wait "$client_a_pid"
client_a_pid=""

wait "$client_b_pid"
client_b_pid=""

# ожидание штатного завершения сервера после отключения клиентов
wait "$server_pid" 2>/dev/null || true
server_pid=""