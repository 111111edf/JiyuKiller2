from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric import ec
base=r"F:\proj\JK2\Base\Temp\encrypt_verify"
key=ec.generate_private_key(ec.SECP256R1())
open(base+r"\ec_private.pem","wb").write(key.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))
print("ec key written")
