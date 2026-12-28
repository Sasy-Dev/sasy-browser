#!/usr/bin/env bash
# Sasy-Browser Benchmark Tool: Reproducible real PSS/RSS memory measurement

TARGET_URL="${1:-https://en.wikipedia.org/wiki/Main_Page}"
OUTPUT_CSV="${2:-tools/benchmark_results.csv}"

echo "======================================================"
echo " Sasy-Browser Memory Benchmark Protocol"
echo " Target URL: $TARGET_URL"
echo "======================================================"

# Check if browser is running; if not, suggest launching it
PIDS=$(pgrep -f 'sasy-browser|WebKitWebProces|WebKitNetworkPr')

if [ -z "$PIDS" ]; then
    echo "Sasy-Browser is not currently running."
    echo "Tip: Run './run.sh $TARGET_URL' in another terminal, then re-run this tool."
    exit 1
fi

echo "Gathering real memory statistics (PSS, RSS, Swap)..."
sleep 2

TOTAL_PSS_KB=0
TOTAL_RSS_KB=0
TOTAL_SWAP_KB=0

printf "%-8s %-20s %-12s %-12s %-12s\n" "PID" "PROCESS" "PSS (MB)" "RSS (MB)" "SWAP (MB)"
printf "%-8s %-20s %-12s %-12s %-12s\n" "------" "--------------------" "--------" "--------" "---------"

for p in $PIDS; do
    COMM=$(cat "/proc/$p/comm" 2>/dev/null || echo "unknown")
    PSS_KB=$(grep -m1 '^Pss:' "/proc/$p/smaps_rollup" 2>/dev/null | awk '{print $2}')
    RSS_KB=$(grep -m1 '^Rss:' "/proc/$p/smaps_rollup" 2>/dev/null | awk '{print $2}')
    SWAP_KB=$(grep -m1 '^VmSwap:' "/proc/$p/status" 2>/dev/null | awk '{print $2}')

    PSS_KB=${PSS_KB:-0}
    RSS_KB=${RSS_KB:-0}
    SWAP_KB=${SWAP_KB:-0}

    TOTAL_PSS_KB=$((TOTAL_PSS_KB + PSS_KB))
    TOTAL_RSS_KB=$((TOTAL_RSS_KB + RSS_KB))
    TOTAL_SWAP_KB=$((TOTAL_SWAP_KB + SWAP_KB))

    PSS_MB=$(awk "BEGIN {printf \"%.2f\", $PSS_KB/1024}")
    RSS_MB=$(awk "BEGIN {printf \"%.2f\", $RSS_KB/1024}")
    SWAP_MB=$(awk "BEGIN {printf \"%.2f\", $SWAP_KB/1024}")

    printf "%-8s %-20s %-12s %-12s %-12s\n" "$p" "$COMM" "$PSS_MB" "$RSS_MB" "$SWAP_MB"
done

TOTAL_PSS_MB=$(awk "BEGIN {printf \"%.2f\", $TOTAL_PSS_KB/1024}")
TOTAL_RSS_MB=$(awk "BEGIN {printf \"%.2f\", $TOTAL_RSS_KB/1024}")
TOTAL_SWAP_MB=$(awk "BEGIN {printf \"%.2f\", $TOTAL_SWAP_KB/1024}")

echo "------------------------------------------------------"
printf "%-29s %-12s %-12s %-12s\n" "TOTAL (Real RAM Used):" "${TOTAL_PSS_MB} MB" "${TOTAL_RSS_MB} MB" "${TOTAL_SWAP_MB} MB"
echo "======================================================"

# Write to CSV log
DATE_STR=$(date -u +"%Y-%m-%dT%H:%M:%SZ")
if [ ! -f "$OUTPUT_CSV" ]; then
    echo "timestamp,target_url,total_pss_mb,total_rss_mb,total_swap_mb" > "$OUTPUT_CSV"
fi
echo "$DATE_STR,\"$TARGET_URL\",$TOTAL_PSS_MB,$TOTAL_RSS_MB,$TOTAL_SWAP_MB" >> "$OUTPUT_CSV"
echo "Result appended to: $OUTPUT_CSV"
