import sys
d = open(sys.argv[1], 'rb').read()
print('static const unsigned char %s[] __attribute__((aligned(16))) = {' % sys.argv[2])
for i in range(0, len(d), 12):
    print('  ' + ', '.join('0x%02x' % b for b in d[i:i+12]) + ',')
print('};')
