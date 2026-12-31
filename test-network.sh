#!/bin/sh
# Tests רשתא with a server on this computer. It needs Python 3.
set -eu
home=$(CDPATH= cd "$(dirname "$0")" && pwd)
d=$(mktemp -d)
server=''
trap '[ -z "$server" ] || { kill "$server"; wait "$server"; } 2>/dev/null || true; rm -rf "$d"' EXIT
cd "$d"
unset http_proxy https_proxy all_proxy HTTP_PROXY HTTPS_PROXY ALL_PROXY
cat > server.py <<'END'
import http.server, threading
together = threading.Barrier(3, timeout=20)
class Handler(http.server.BaseHTTPRequestHandler):
    def answer(self, status, body=b'', **headers):
        self.send_response(status)
        for name, value in headers.items():
            self.send_header(name, value)
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        if self.command != 'HEAD':
            self.wfile.write(body)
    def do_GET(self):
        path = self.path
        if path == '/text': self.answer(200, 'שלום\nעולם'.encode())
        elif path == '/empty': self.answer(200)
        elif path == '/big': self.answer(200, b'x' * 300000)
        elif path == '/huge': self.answer(200, b'x' * (65 << 20))
        elif path == '/zero': self.answer(200, b'a\0b')
        elif path == '/moved': self.answer(302, Location='/text')
        elif path == '/around': self.answer(302, Location='/around')
        elif path == '/file': self.answer(302, Location='file:///etc/hosts')
        elif path == '/together':
            # Answers only once three requests have arrived.
            try:
                together.wait()
                self.answer(200, b'together')
            except threading.BrokenBarrierError: self.answer(500)
        elif path == '/agent': self.answer(200, self.headers['User-Agent'].encode())
        else: self.answer(404)
    do_HEAD = do_GET
    def do_POST(self):
        body = self.rfile.read(int(self.headers['Content-Length']))
        self.answer(200, self.headers['Content-Type'].encode() + b'|' + body)
    def log_message(self, *arguments):
        pass
server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
with open('port.new', 'w') as file:
    file.write(str(server.server_port))
import os
os.rename('port.new', 'port')
server.serve_forever()
END
python3 server.py & server=$!
tries=0
until [ -f port ]; do
    tries=$((tries+1)); [ $tries -lt 100 ] || { echo "The server did not start" >&2; exit 1; }
    sleep 0.1
done
url=http://127.0.0.1:$(cat port)
# One program, which is told what to do.
cat > net.sugya <<'END'
אייתי עלמא
אייתי רשתא
יהא א = עלמא.ארגומנטים()
אי א[0] == "get"
    תא שמע(רשתא.קרא(א[1]))
הדרן
אי א[0] == "size"
    תא שמע(רשתא.קרא(א[1]).מנין())
הדרן
אי א[0] == "post"
    תא שמע(רשתא.שלח(א[1], א[2]))
הדרן
אי א[0] == "exists"
    תא שמע(רשתא.קיים(א[1]))
הדרן
END
"$home/sugya" build net.sugya ${OPT:-} -o net > /dev/null
same() {
    want=$1; shift
    got=$(./net "$@") || { echo "Failed: $*" >&2; exit 1; }
    [ "$got" = "$want" ] || { echo "Failed: $*: $got" >&2; exit 1; }
}
rejects() {
    pattern=$1; shift
    status=0
    ./net "$@" > out 2> err || status=$?
    [ $status = 1 ] && [ ! -s out ] && grep -q "$pattern" err || { echo "Failed: $*: status $status" >&2; cat err >&2; exit 1; }
}
answers() {
same 'שלום
עולם' get "$url/text"
same 'שלום
עולם' get "$url/moved"
same '' get "$url/empty"
same sugya get "$url/agent"
same 300000 size "$url/big"
same 'text/plain; charset=utf-8|א & b=1' post "$url/" 'א & b=1'
same 'text/plain; charset=utf-8|' post "$url/" ''
same 1 exists "$url/text"
same 1 exists "$url/zero"
same 0 exists "$url/missing"
same 0 exists http://127.0.0.1:1/
rejects "קשיא: אין תשובה מן $url/missing (HTTP 404)" get "$url/missing"
rejects 'אינה מילתא' get "$url/zero"
rejects 'גדולה מדי' get "$url/huge"
rejects 'אין תשובה' get "$url/around"
rejects 'אין תשובה' get http://127.0.0.1:1/
# An address never reaches the files of this computer.
rejects 'אין תשובה' get "$url/file"
rejects 'אין תשובה' get file:///etc/hosts
rejects 'אין תשובה' get /etc/hosts
same 0 exists file:///etc/hosts
}
answers
# The same with המתן, which uses other functions of libcurl.
sed 's/רשתא\.[^(]*(א\[1\][^)]*)/(המתן &)/' net.sugya > waiting.sugya
[ "$(grep -c 'המתן רשתא' waiting.sugya)" = 4 ]
"$home/sugya" build waiting.sugya ${OPT:-} -f -o net > /dev/null
answers
# Several requests at once, while another task goes on.
cat > together.sugya <<'END'
אייתי עלמא
אייתי רשתא
אדהכי מהלך מילתא הבא(מילתא כתובת)
    הדר המתן רשתא.קרא(כתובת)
הדרן
אדהכי מהלך ספור()
    כל א מן 0 עד 3
        תא שמע(א)
        המתן הבטחה.השהה(1)
    הדרן
הדרן
יהא כתובת = עלמא.ארגומנטים()[0]
יהא דפים = [הבא(כתובת), הבא(כתובת), הבא(כתובת)]
המתן ספור()
כל דף בגו המתן הבטחה.כולם(דפים)
    תא שמע(דף)
הדרן
END
"$home/sugya" build together.sugya ${OPT:-} -f -o net > /dev/null
same '0
1
2
together
together
together' "$url/together"
SUGYA_TRACE=1 ./net "$url/together" 2> trace > /dev/null
[ "$(grep -c '^new' trace)" = "$(grep -c '^release.* refs=0$' trace)" ] || { echo "Leaked" >&2; exit 1; }
# A failed request can be caught, and then releases everything too.
cat > caught.sugya <<'END'
אייתי עלמא
אייתי רשתא
יהא כתובת = עלמא.ארגומנטים()[0]
כל דף בגו ["/missing", "/text", "/zero", "/moved"]
    נסי
        תא שמע(רשתא.קרא(כתובת צרף דף))
    תירוץ ק
        תא שמע(ק.הודעה)
    לבסוף
        תא שמע(דף)
    הדרן
הדרן
END
sed 's/רשתא\.קרא([^)]*)/(המתן &)/' caught.sugya > caught-waiting.sugya
grep -q 'המתן רשתא' caught-waiting.sugya
for f in caught caught-waiting; do
    "$home/sugya" build $f.sugya ${OPT:-} -f -o net > /dev/null
    status=0
    SUGYA_TRACE=1 ./net "$url" > out 2> trace || status=$?
    [ $status = 0 ] && [ "$(cat out)" = "אין תשובה מן $url/missing (HTTP 404)
/missing
שלום
עולם
/text
אין תשובה מן $url/zero (התשובה אינה מילתא)
/zero
שלום
עולם
/moved" ] || { echo "Failed: $f: status $status" >&2; cat out >&2; exit 1; }
    [ "$(grep -c '^new' trace)" = "$(grep -c '^release.* refs=0$' trace)" ] || { echo "Leaked: $f" >&2; exit 1; }
done
echo "Passed network ${OPT:-default}"
