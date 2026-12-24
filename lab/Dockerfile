# A small container that only answers pings. We break its network on purpose
# with "tc" (netem) to test the probes.
FROM alpine:3.25.1
RUN apk add --no-cache iproute2-tc
CMD ["sleep", "infinity"]
