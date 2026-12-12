# lab4.ps1 — ЛР4, вариант 2 (Windows / Git OpenSSL)
# Root/inter CA RSA-3072, server RSA-2048, ECDHE P-256, TLS_AES_256_GCM_SHA384
# Задача: root pathlen:0 + intermediate → path length constraint exceeded
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $root
Get-Process openssl -ErrorAction SilentlyContinue | Stop-Process -Force

$openssl = "C:\Program Files\Git\usr\bin\openssl.exe"
if (-not (Test-Path $openssl)) {
    $found = Get-Command openssl -ErrorAction SilentlyContinue
    if ($found) { $openssl = $found.Source }
}
if (-not (Test-Path $openssl)) {
    throw "openssl не найден. Ожидается Git OpenSSL: C:\Program Files\Git\usr\bin\openssl.exe"
}

function Invoke-OpenSsl {
    Write-Host "> openssl $($args -join ' ')"
    & $openssl @args
    if ($LASTEXITCODE -ne 0) { throw "openssl завершился с кодом $LASTEXITCODE" }
}

function Attempt-OpenSsl {
    param(
        [Parameter(Mandatory)][string]$Label,
        [Parameter(ValueFromRemainingArguments = $true)][string[]]$OpenSslArgs
    )
    Write-Host "`n[$Label]"
    Write-Host "> openssl $($OpenSslArgs -join ' ')"
    $prev = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    $output = & $openssl @OpenSslArgs 2>&1
    $script:LastAttemptExit = $LASTEXITCODE
    $ErrorActionPreference = $prev
    foreach ($line in $output) { Write-Host "$line" }
    Write-Host "<<< exit=$script:LastAttemptExit"
    return $script:LastAttemptExit
}

Remove-Item -Recurse -Force ca, out, keys -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force ca\newcerts, out, keys, ca\pathlen | Out-Null
$utf8 = New-Object System.Text.UTF8Encoding $false
[System.IO.File]::WriteAllText("$root\ca\index.txt", "", $utf8)
[System.IO.File]::WriteAllText("$root\ca\index.txt.attr", "unique_subject = no`n", $utf8)
[System.IO.File]::WriteAllText("$root\ca\serial", "1000`n", $utf8)
[System.IO.File]::WriteAllText("$root\ca\crlnumber", "1000`n", $utf8)

@"
[ ca ]
default_ca = CA_default

[ CA_default ]
dir = ./ca
database = `$dir/index.txt
new_certs_dir = `$dir/newcerts
certificate = `$dir/cacert.pem
serial = `$dir/serial
crlnumber = `$dir/crlnumber
private_key = `$dir/cakey.pem
default_md = sha256
default_days = 365
default_crl_days = 30
policy = policy_any
copy_extensions = copy
unique_subject = no

[ policy_any ]
commonName = supplied

[ req ]
prompt = no
distinguished_name = dn

[ dn ]

[ v3_root ]
basicConstraints = critical,CA:true,pathlen:1
keyUsage = critical,keyCertSign,cRLSign
subjectKeyIdentifier = hash
authorityKeyIdentifier = keyid:always

[ v3_inter ]
basicConstraints = critical,CA:true,pathlen:0
keyUsage = critical,keyCertSign,cRLSign
subjectKeyIdentifier = hash
authorityKeyIdentifier = keyid:always

[ v3_server ]
basicConstraints = critical,CA:false
keyUsage = critical,digitalSignature
extendedKeyUsage = serverAuth
subjectAltName = DNS:localhost,IP:127.0.0.1
subjectKeyIdentifier = hash
authorityKeyIdentifier = keyid:always

[ v3_root_pl0 ]
basicConstraints = critical,CA:true,pathlen:0
keyUsage = critical,keyCertSign,cRLSign
subjectKeyIdentifier = hash
authorityKeyIdentifier = keyid:always

[ v3_leaf ]
basicConstraints = critical,CA:false
keyUsage = critical,digitalSignature
extendedKeyUsage = serverAuth
subjectAltName = DNS:localhost,IP:127.0.0.1
subjectKeyIdentifier = hash
authorityKeyIdentifier = keyid:always
"@ | Set-Content -Encoding ascii openssl.cnf

Write-Host "== Корень RSA-3072, pathlen:1 =="
Invoke-OpenSsl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:3072 -out ca\root.key
Invoke-OpenSsl req -new -x509 -key ca\root.key -out ca\root.crt -days 3650 `
    -subj "/C=BY/O=Lab PKI/CN=Lab Root CA RSA3072" -config openssl.cnf -extensions v3_root

Write-Host "== Промежуточный CA RSA-3072, pathlen:0 =="
Invoke-OpenSsl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:3072 -out ca\inter.key
Invoke-OpenSsl req -new -key ca\inter.key -out ca\inter.csr -subj "/C=BY/O=Lab PKI/CN=Lab Intermediate CA RSA"
Copy-Item ca\root.crt ca\cacert.pem
Copy-Item ca\root.key ca\cakey.pem
Invoke-OpenSsl ca -batch -config openssl.cnf -extensions v3_inter -in ca\inter.csr -out ca\inter.crt -days 1825

Write-Host "== Сервер RSA-2048 =="
Invoke-OpenSsl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:2048 -out out\server.key
Invoke-OpenSsl req -new -key out\server.key -out out\server.csr -subj "/C=BY/O=Lab PKI/CN=localhost"
Copy-Item ca\inter.crt ca\cacert.pem
Copy-Item ca\inter.key ca\cakey.pem
Invoke-OpenSsl ca -batch -config openssl.cnf -extensions v3_server -in out\server.csr -out out\server.crt
Get-Content out\server.crt, ca\inter.crt | Set-Content out\fullchain.pem

Write-Host "== Поля сертификатов =="
Invoke-OpenSsl x509 -in ca\root.crt -noout -subject -issuer -ext basicConstraints
Invoke-OpenSsl x509 -in ca\inter.crt -noout -subject -issuer -ext basicConstraints
Invoke-OpenSsl x509 -in out\server.crt -noout -subject -issuer -ext "subjectAltName,extendedKeyUsage,basicConstraints"

Write-Host "== Цепочка (ожидаем OK) =="
Invoke-OpenSsl verify -CAfile ca\root.crt -untrusted ca\inter.crt out\server.crt

Write-Host "`n============================================================"
Write-Host "== ЗАДАЧА ВАРИАНТА 2: pathlen constraint =="
Write-Host "Корень pathlen:0 → промежуточный CA → лист"
Write-Host "Ожидаем: path length constraint exceeded (error 25)"
Write-Host "============================================================"

$pl = "ca\pathlen"
Write-Host "--- Шаг 1: корень с pathlen:0 ---"
Invoke-OpenSsl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:3072 -out "$pl\root_pl.key"
Invoke-OpenSsl req -new -x509 -key "$pl\root_pl.key" -out "$pl\root_pl.crt" -days 3650 `
    -subj "/C=BY/O=Lab PKI/CN=Lab Root Pathlen0" -config openssl.cnf -extensions v3_root_pl0
Invoke-OpenSsl x509 -in "$pl\root_pl.crt" -noout -ext basicConstraints

Write-Host "--- Шаг 2: промежуточный CA под pathlen:0 ---"
Invoke-OpenSsl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:3072 -out "$pl\inter_pl.key"
Invoke-OpenSsl req -new -key "$pl\inter_pl.key" -out "$pl\inter_pl.csr" `
    -subj "/C=BY/O=Lab PKI/CN=Lab Intermediate Under Pathlen0"
Copy-Item "$pl\root_pl.crt" ca\cacert.pem
Copy-Item "$pl\root_pl.key" ca\cakey.pem
# подпись через x509 -req (отдельная ветка, не openssl ca)
Invoke-OpenSsl x509 -req -in "$pl\inter_pl.csr" -CA "$pl\root_pl.crt" -CAkey "$pl\root_pl.key" `
    -CAcreateserial -days 1825 -extfile openssl.cnf -extensions v3_inter -out "$pl\inter_pl.crt"

Write-Host "--- Шаг 3: лист под промежуточным ---"
Invoke-OpenSsl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:2048 -out "$pl\leaf.key"
Invoke-OpenSsl req -new -key "$pl\leaf.key" -out "$pl\leaf.csr" -subj "/C=BY/O=Lab PKI/CN=localhost"
Invoke-OpenSsl x509 -req -in "$pl\leaf.csr" -CA "$pl\inter_pl.crt" -CAkey "$pl\inter_pl.key" `
    -CAcreateserial -days 365 -extfile openssl.cnf -extensions v3_leaf -out "$pl\leaf.crt"

Write-Host "`n*** НЕГАТИВ: root(pathlen:0) → inter → leaf ***"
$plFail = Attempt-OpenSsl "pathlen FAIL (ожидаем error 25 / path length constraint exceeded)" `
    verify -CAfile "$pl\root_pl.crt" -untrusted "$pl\inter_pl.crt" "$pl\leaf.crt"
if ($plFail -eq 0) {
    throw "pathlen:0 не сработал: verify не должен был пройти"
}
Write-Host "OK: verify упал с exit=$plFail (path length constraint exceeded)"

Write-Host "`n*** КОНТРОЛЬ: тот же корень подписывает лист напрямую ***"
Invoke-OpenSsl x509 -req -in "$pl\leaf.csr" -CA "$pl\root_pl.crt" -CAkey "$pl\root_pl.key" `
    -CAcreateserial -days 365 -extfile openssl.cnf -extensions v3_leaf -out "$pl\leaf_direct.crt"
$plOk = Attempt-OpenSsl "контроль OK: root(pathlen:0) → leaf напрямую" `
    verify -CAfile "$pl\root_pl.crt" "$pl\leaf_direct.crt"
if ($plOk -ne 0) {
    throw "контроль pathlen провалился: прямой лист должен проходить"
}

Write-Host "`n*** Справка: основная цепочка root(pathlen:1) → inter → leaf ***"
Attempt-OpenSsl "основная цепочка OK" `
    verify -CAfile ca\root.crt -untrusted ca\inter.crt out\server.crt | Out-Null

@"
server {
    listen 8443 ssl;
    server_name localhost;
    ssl_certificate     out/fullchain.pem;
    ssl_certificate_key out/server.key;
    ssl_protocols TLSv1.3;
    ssl_conf_command Ciphersuites TLS_AES_256_GCM_SHA384;
    ssl_ecdh_curve prime256v1;
    location / { return 200 "tls13 variant2 ok`n"; }
}
"@ | Set-Content -Encoding ascii nginx.conf

Write-Host "`nГотово. nginx.conf: TLS_AES_256_GCM_SHA384, ssl_ecdh_curve prime256v1."
Write-Host "nginx/tshark/curl в этой среде не обязательны: CA и pathlen уже проверены."
Write-Host "Каталоги ca/, out/, keys/ — в .gitignore."
