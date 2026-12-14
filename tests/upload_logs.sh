#!/bin/bash
TOKEN=$(curl --silent https://paste.ee/ |egrep 'token' | awk '{print $NF }' | cut -f2 -d'"')
data=$(node -e 'console.log(new URLSearchParams({_token: process.argv[1], expiration: 86400, expiration_views: "", description: `lithtech build-log ubuntu 14.04 (${process.argv[2]} - ${process.argv[3]})`, "paste[section1][name]": "", "paste[section1][syntax]": "text", fixlines: "true", jscheck: "validate"}).toString())' "$TOKEN" "$TRAVIS" "$CI")
curl --silent 'https://paste.ee/paste' -H 'Host: paste.ee' -H 'Referer: https://paste.ee/' --data "$data" --data-urlencode paste%5Bsection1%5D%5Bcontents%5D@make.build.log | grep title
