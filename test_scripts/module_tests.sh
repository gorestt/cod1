#!/usr/bin/env bash
# Интеграционная проверка модуля генератора ПСП через curl
B=http://localhost:8080/api/v1.1
tok() { curl -s -X POST $B/auth/login -H 'Content-Type: application/json' -d "{\"username\":\"$1\",\"password\":\"$2\"}" | sed -E 's/.*"token":"([^"]+)".*/\1/'; }
U=$(tok user1 user1); A=$(tok admin1 admin1); O=$(tok owner1 owner1)
body() { echo "{\"modulus\":$1,\"multiplier\":$2,\"increment\":$3,\"seed\":$4,\"count\":$5,\"min_value\":$6,\"max_value\":$7,\"bins\":$8}"; }
call() { # id токен тело
  local code; code=$(curl -s -o /tmp/mb -w '%{http_code}' -X POST $B/works/calc-individual \
     ${2:+-H "Authorization: Bearer $2"} -H 'Content-Type: application/json' -d "$3")
  local out; out=$(sed -E 's/"sequence":\[([^]]{0,60})[^]]*\]/"sequence":[\1...]/' /tmp/mb)
  printf '%-4s %s %s\n' "$1" "$code" "$out"
}
echo "== Корректные данные"
call K1 "$U" "$(body 16 5 3 7 8 1 6 6)"
call K2 "$U" '{ "bins":6, "max_value":6, "min_value":1, "count":8, "seed":7, "increment":3, "multiplier":5, "modulus":16 }'
call K3 "$U" "$(body 16 3 3 7 16 0 15 4)"
call K4 "$U" "$(body 16 4 3 7 8 0 15 4)"
call K5 "$U" "$(body 4294967296 1664525 1013904223 12345 1000 0 99 10)"
call K6 "$U" "$(body 2147483647 16807 0 1 1000 1 100 10)"
call K7 "$U" "$(body 256 129 1 0 1000 0 9 10)"
echo "== Граничные значения"
call G1 "$U" "$(body 2 1 1 0 4 0 1 2)"
call G2 "$U" "$(body 4294967297 5 3 7 8 1 6 6)"
call G3 "$U" "$(body 16 5 3 7 10000 1 6 6)"
call G4 "$U" "$(body 16 5 3 7 10001 1 6 6)"
call G5 "$U" "$(body 16 5 3 7 8 0 15 4)"
call G6 "$U" "$(body 16 5 3 7 8 0 16 4)"
call G7 "$U" "$(body 1024 5 3 7 100 1 100 50)"
call G8 "$U" "$(body 1024 5 3 7 100 1 100 51)"
call G9 "$U" "$(body 16 5 3 7 8 1 6 1)"
call G10 "$U" "$(body 4294967296 1664525 1013904223 1 100 -1000000000 1000000000 10)"
call G11 "$U" "$(body 4294967296 1664525 1013904223 1 100 -1000000001 0 10)"
echo "== Неверные данные"
call N1 "$U" "$(body 16 0 3 7 8 1 6 6)"
call N2 "$U" "$(body 16 16 3 7 8 1 6 6)"
call N3 "$U" "$(body 16 5 -1 7 8 1 6 6)"
call N4 "$U" "$(body 16 5 3 16 8 1 6 6)"
call N5 "$U" "$(body 16 5 0 0 8 1 6 6)"
call N6 "$U" "$(body 16 5 3 7 0 1 6 6)"
call N7 "$U" "$(body 16 5 3 7 8 6 6 2)"
call N8 "$U" "$(body 16 5 3 7.5 8 1 6 6)"
call N9 "$U" "$(body 16 5 3 '"7"' 8 1 6 6)"
call N10 "$U" "$(body 16 5 3 null 8 1 6 6)"
call N11 "$U" "$(body 16 5 3 true 8 1 6 6)"
call N12 "$U" "$(body 1e400 5 3 7 8 1 6 6)"
echo "== Неполные данные"
call P1 "$U" '{"modulus":16,"multiplier":5,"increment":3,"count":8,"min_value":1,"max_value":6,"bins":6}'
call P2 "$U" '{}'
call P3 "$U" 'hello'
call P4 "$U" ''
echo "== Авторизация"
call A1 "" "$(body 16 5 3 7 8 1 6 6)"
call A2 "TKfake" "$(body 16 5 3 7 8 1 6 6)"
printf '%-4s %s\n' A3 "$(curl -s -o /dev/null -w '%{http_code}' $B/works/history-individual)"
printf '%-4s %s\n' A4 "$(curl -s -o /dev/null -w '%{http_code}' $B/admin/run-tests-individual)"
printf '%-4s %s\n' A5 "$(curl -s -o /dev/null -w '%{http_code}' -H "Authorization: Bearer $U" $B/admin/run-tests-individual)"
printf '%-4s %s\n' A6 "$(curl -s -H "Authorization: Bearer $A" $B/admin/run-tests-individual | grep -o '"total_tests":[0-9]*,"passed":[0-9]*,"failed":[0-9]*')"
printf '%-4s %s\n' A7 "$(curl -s -H "Authorization: Bearer $O" $B/admin/run-tests-individual | grep -o '"total_tests":[0-9]*,"passed":[0-9]*,"failed":[0-9]*')"
printf '%-4s %s\n' A8 "$(curl -s -H "Authorization: Bearer $U" "$B/works/history-individual?limit=3" | grep -o '"id":[0-9]*' | tr '\n' ' ')"
printf '%-4s %s\n' A9 "$(curl -s $B/counters)"
