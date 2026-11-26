!!FP2.0
ADD R1, fragment.texcoord[1], fragment.texcoord[2];
LRP R1.xyz, fragment.texcoord[3].wwww, fragment.texcoord[3], R1;
MOV result.color, R1;
END
