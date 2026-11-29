!!VP2.0
# a model the RSX turns and lights (docs/PLAN-GPU-TL.md). Attributes: position (x y z), texcoord0 (u v), texcoord1 (nx ny nz),
# texcoord2 (the vertex colour's bytes, r g b a). Constants:
#   c[0] W's row   c[1] x's row (x in pixels times W)   c[2] y's row   (each on (x y z 1) of the model)
#   c[3] the light (xyz, in the model's space) and the ambient (w)      c[4] the face colour (r g b a)
#   c[5] (1 if lit, 1 if vertex colours, 0, 0)    c[6] (1 1 1 1)   c[7] (2/640, 2/480, 0, 0)
#   c[8] (a, c, 0, 0): the depth of 1/w = m * 2^e is (e + m) * a + c
# The outputs are the ones of the plain program: clip position, uv, the base colour in texcoord1, the others zero.
DP4 R1.x, c[0], vertex.position;
DP4 R1.y, c[1], vertex.position;
DP4 R1.z, c[2], vertex.position;
MAD R2.x, R1.y, c[7].x, -R1.x;
MAD R2.y, -R1.z, c[7].y, R1.x;
MOV R2.w, R1.x;
RCP R3.x, R1.x;
LG2 R3.y, R3.x;
FLR R3.y, R3.y;
EX2 R3.z, R3.y;
RCP R3.z, R3.z;
MUL R3.w, R3.x, R3.z;
ADD R3.w, R3.w, R3.y;
MAD R3.w, R3.w, c[8].x, c[8].y;
MAX R3.w, R3.w, -c[6].x;
MIN R3.w, R3.w, c[6].x;
MUL R2.z, R3.w, R1.x;
MOV result.position, R2;
MOV result.texcoord[0], vertex.texcoord[0];
DP3 R4.x, vertex.texcoord[1], c[3];
MAX R4.x, R4.x, c[7].z;
ADD R4.x, R4.x, c[3].w;
MUL R5, c[4], R4.x;
MOV R5.w, c[4].w;
MUL R6, c[4], vertex.texcoord[2];
ADD R5, R5, -c[4];
ADD R6, R6, -c[4];
MOV R9, c[4];
MAD R7, R5, c[5].x, R9;
MAD R7, R6, c[5].y, R7;
MAX R7, R7, c[7].z;
MIN R7, R7, c[6];
MOV result.texcoord[1], R7;
MOV result.texcoord[2], c[7].zzzz;
MOV result.texcoord[3], c[7].zzzz;
END
