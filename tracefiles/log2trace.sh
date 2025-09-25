#!/bin/sh

awk '/DEBUG/ { gsub(",", ""); gsub("[A-Z]+=", "");
    print $4 " " $2 " " $5 " " $6 " " $7 " " $8 " " $9}' $1
