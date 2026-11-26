import base64

from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import padding

base = r"F:\proj\JK2\Base\Temp\encrypt_verify"
key = serialization.load_pem_private_key(
    open(base + r"\rsa_private.pem", "rb").read(), password=None)
cipher = base64.b64decode(open(base + r"\rsa_cpp_oaep256.b64", "rb").read())
plain = key.decrypt(
    cipher,
    padding.OAEP(mgf=padding.MGF1(hashes.SHA256()),
                 algorithm=hashes.SHA256(), label=None))
print("python decrypted:", plain.decode())
assert plain == b"RSA cross-check message: hello OAEP-SHA256", plain
print("RSA cross-check OK")
