#!/usr/bin/env bash
# Проверка эндпоинтов сервера rest-c. Выводит: метод путь -> код тело
B=http://localhost:8080/api/v1.1
tok() { curl -s -X POST $B/auth/login -H 'Content-Type: application/json' -d "{\"username\":\"$1\",\"password\":\"$2\"}" | sed -E 's/.*"token":"([^"]+)".*/\1/'; }
req() { # метод путь токен тело
  local m=$1 p=$2 t=$3 d=$4
  local args=(-s -o /tmp/body -w '%{http_code}' -X "$m" "$B$p")
  [ -n "$t" ] && args+=(-H "Authorization: Bearer $t")
  [ -n "$d" ] && args+=(-H 'Content-Type: application/json' -d "$d")
  local code; code=$(curl "${args[@]}")
  printf '%-4s %-6s %-28s -> %s %s\n' "$5" "$m" "$p" "$code" "$(head -c 150 /tmp/body)"
}
U=$(tok user1 user1); A=$(tok admin1 admin1); O=$(tok owner1 owner1)
req POST /auth/register "" '{"username":"user2","password":"pass2"}' 1
req POST /auth/register "" '{"username":"user2","password":"pass2"}' 2
req POST /auth/register "" '{"username":"u3","password":"12"}' 3
req POST /auth/login "" '{"username":"user1","password":"bad"}' 4
req GET /auth/profile "$U" "" 5
req GET /auth/profile "" "" 6
req POST /auth/refresh "$U" "" 7
req POST /works/calc "$U" '{"data":[15,25,35,7,7]}' 8
req POST /works/calc "$U" '{"data":[]}' 9
req GET /auth/users "" "" 10
req GET /auth/users "$U" "" 11
req GET /auth/users "$A" "" 12
req PUT /auth/users/password "$U" '{"username":"admin1","new_password":"hack1"}' 13
req PUT /auth/users/password "$A" '{"username":"owner1","new_password":"owner1"}' 14
req PUT /auth/users/password "$A" '{"username":"ghost","new_password":"ghost1"}' 15
req PUT /auth/users/password "$A" '{"username":"user1","new_password":"user1"}' 16
req GET /admin/stats "" "" 17
req GET /admin/stats "$A" "" 18
req GET /admin/run-tests "$U" "" 19
req GET /admin/run-tests "$A" "" 20
req GET "/history?limit=-1" "" "" 21
req GET /counters "" "" 22
req POST /works/calc-individual "$U" '{"marketing_spend":500}' 23
req GET /works/history-individual "$U" "" 24
req DELETE /auth/users "" '{"username":"user2"}' 25
req DELETE /auth/users "$A" '{"username":"owner1"}' 26
req DELETE /auth/users "$A" '{"username":"admin1"}' 27
req POST /auth/logout "$O" "" 28
