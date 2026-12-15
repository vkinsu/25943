
OUT=${1:-big.txt}
SIZE=${2:-65536}
TAG=${3:-client}

ALPHA='abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ'

BLOCK="$ALPHA$ALPHA$ALPHA$ALPHA$ALPHA$ALPHA$ALPHA$ALPHA$ALPHA$ALPHA$ALPHA$ALPHA$ALPHA$ALPHA$ALPHA$ALPHA$ALPHA$ALPHA$ALPHA$ALPHA$ALPHA"
BLEN=1040

: > "$OUT"
i=0
while [ `wc -c < "$OUT"` -lt "$SIZE" ]; do
    printf '%s' "$BLOCK" >> "$OUT"
    i=`expr $i + 1`
    if [ "$i" -gt 100000 ]; then
        break
    fi
done

dd if="$OUT" of="$OUT.tmp" bs="$SIZE" count=1 2>/dev/null
mv "$OUT.tmp" "$OUT"

{
    printf '=== TAG %s BEGIN ===\n' "$TAG"
    cat "$OUT"
    printf '\n=== TAG %s END ===\n' "$TAG"
} > "$OUT.tag"
mv "$OUT.tag" "$OUT"

SIZENOW=`wc -c < "$OUT"`
echo "создан файл $OUT, размер $SIZENOW байт, метка $TAG"
