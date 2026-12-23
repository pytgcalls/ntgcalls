import base64
import os
import struct

from pyrogram import Client
from pyrogram.storage import Storage

DIALOG_LIMIT = 100
ADDRESS_SIZES = {263: 4, 275: 16}
PLACEHOLDER_USER_ID = 1


def session_string(api_id):
    data = base64.urlsafe_b64decode(os.environ['TG_SESSION'][1:])
    dc, _, _, key = struct.unpack(f'>B{ADDRESS_SIZES[len(data)]}sH256s', data)
    packed = struct.pack(
        Storage.SESSION_STRING_FORMAT,
        dc,
        api_id,
        False,
        key,
        PLACEHOLDER_USER_ID,
        False,
    )
    return base64.urlsafe_b64encode(packed).decode().rstrip('=')


async def connect():
    api_id = int(os.environ['TG_API_ID'])
    client = Client(
        'bench',
        api_id=api_id,
        api_hash=os.environ['TG_API_HASH'],
        session_string=session_string(api_id),
        in_memory=True,
        no_updates=False,
    )
    await client.start()
    await client.storage.user_id(client.me.id)
    async for _ in client.get_dialogs(limit=DIALOG_LIMIT):
        pass
    return client
