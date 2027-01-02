#!/usr/bin/env bash
# Lance les quatre cibles libFuzzer en même temps. Utilisé par GitHub, marche aussi sous Linux.
#
#   bash tests/fuzz/lancer.sh <dossier de compilation> <secondes>
#
# corpus/<cible>/ : entrées intéressantes, enrichies à chaque passage. echecs/ : entrées fautives.
set -u
programmes=$1
secondes=$2
ici=$(dirname "$0")
cibles=(fuzz_liaison fuzz_commandes fuzz_bluetooth fuzz_servos)
declare -A pid
mkdir -p echecs

for c in "${cibles[@]}"; do
  mkdir -p "corpus/$c"
  cas=()
  [ -d "$ici/cas/$c" ] && cas=("$ici/cas/$c")
  "$programmes/$c" "corpus/$c" "${cas[@]}" -max_total_time="$secondes" -max_len=1024 -len_control=0 \
    -timeout=20 -print_final_stats=1 -artifact_prefix="echecs/$c-" >"echecs/$c.log" 2>&1 &
  pid[$c]=$!
done

code=0
for c in "${cibles[@]}"; do
  if wait "${pid[$c]}"; then
    essais=$(sed -n 's/^stat::number_of_executed_units: *//p' "echecs/$c.log")
    echo "$c : aucune règle fausse, ${essais:-?} essais, $(find "corpus/$c" -type f | wc -l) entrées gardées"
    if [ -z "$essais" ] || [ "$essais" -lt 1000 ]; then
      echo "$c : trop peu d'essais pour conclure"
      tail -n 20 "echecs/$c.log"
      code=1
    fi
  else
    echo "$c : ÉCHEC"
    tail -n 60 "echecs/$c.log"
    code=1
  fi
done
exit $code
