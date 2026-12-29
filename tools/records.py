"""Legacy AM20 exchange and verified host storage for the C librarian."""
import ctypes as ct
import os
import struct
import zlib

RECORD=struct.Struct('<4sB36f15B')
Values=ct.c_float*36
Routes=ct.c_uint8*15
Persist=ct.CFUNCTYPE(ct.c_bool,ct.c_void_p)


def checksum(data):
    return struct.pack('<I',zlib.crc32(data))


def encode(lib):
    values, routes=Values(),Routes()
    if not lib.snapshot(values,routes,0):
        raise ValueError('Snapshot failed')
    rack=lib.current_rack()
    data=RECORD.pack(b'AM20',(rack<<4)|2 if rack else 1,*values,*routes)
    return data+checksum(data)


def restore(lib,data):
    if len(data)!=RECORD.size+4 or checksum(data[:-4])!=data[-4:]:
        raise ValueError('Invalid length or checksum')
    magic,version,*fields=RECORD.unpack(data[:-4])
    if magic!=b'AM20' or (version!=1 and (version<16 or version&15!=2)):
        raise ValueError('Unknown patch version')
    if not lib.snapshot(Values(*fields[:36]),Routes(*fields[36:]),1+(version>>4)):
        raise ValueError('Invalid control or cable')


def _read(path,size):
    try:
        with path.open('rb') as f:
            return f.read(size+1)
    except FileNotFoundError:
        return None


def _replace(path,data,backup=None,expected=None):
    # Exclusive sibling temp is also the writer lock. Never remove a temp we
    # did not create, including after a prior interrupted transaction.
    temp=path.with_name(path.name+'.tmp')
    f=temp.open('xb')
    published=False
    try:
        with f:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
        if _read(temp,len(data))!=data:
            raise OSError('Temporary readback failed')
        if backup is not None:
            if _read(path,len(data))!=expected:
                raise OSError('Bank changed on disk; reopen the bench')
            if expected is not None:
                _replace(backup,expected)
            elif _read(backup,len(data)) is not None:
                raise OSError('Backup exists; recover before saving')
        os.replace(temp,path)
        published=True
        if os.name=='posix':
            fd=os.open(path.parent,os.O_RDONLY)
            try:
                os.fsync(fd)
            finally:
                os.close(fd)
        if _read(path,len(data))!=data:
            raise OSError('Replacement readback failed')
    finally:
        if not published:
            temp.unlink(missing_ok=True)


def save(lib,path):
    _replace(path,encode(lib))


class BankFile:
    """One bench session. Only the C codec interprets an AMBK image."""
    def __init__(self,lib,path):
        self.lib=lib
        self.path=path
        self.backup=path.with_name(path.name+'.bak')
        self.size=lib.desk_bytes()
        self.image=None
        self.warning=self.error=''
        lib.desk_decode.argtypes=(ct.c_char_p,ct.c_size_t)
        lib.desk_confirm.argtypes=(Persist,)
        try:
            data=_read(path,self.size)
            if data is None and _read(self.backup,self.size) is None:
                return
            if data is not None and lib.desk_decode(data,len(data)):
                self.image=data
                return
            self.warning='Invalid or missing bank; saves disabled'
        except OSError as err:
            self.warning=f'Bank read failed: {err}'
        # Never rotate an unreadable primary over the last good copy.
        try:
            data=_read(self.backup,self.size)
            if data is not None and lib.desk_decode(data,len(data)):
                self.warning='Backup loaded read-only; recover bank before saving'
        except OSError as err:
            self.warning=f'Backup read failed: {err}'

    def confirm(self):
        self.error=''

        @Persist
        def persist(pointer):
            # ctypes must always see a definite false on a failed write.
            try:
                if self.warning:
                    self.error=self.warning
                    return False
                data=ct.string_at(pointer,self.size)
                self.path.parent.mkdir(parents=True,exist_ok=True)
                _replace(self.path,data,self.backup,self.image)
                self.image=data
                return True
            except BaseException as err:
                self.error=f'Bank save failed: {err}'
                return False

        return self.lib.desk_confirm(persist)


def verify(lib,patched,path):
    assert encode(lib)!=patched
    restore(lib,patched)
    assert encode(lib)==patched

    def reject(data):
        try:
            restore(lib,data)
        except ValueError:
            assert encode(lib)==patched
            return
        raise AssertionError('Invalid patch accepted')

    for i in range(len(patched)):
        bad=bytearray(patched)
        bad[i]^=1
        reject(bad)
        reject(patched[:i])
    for start,invalid in [(5,struct.pack('<f',float('nan'))),(RECORD.size-1,b'\xff'),(4,b'\x02')]:
        bad=bytearray(patched[:-4])
        bad[start:start+len(invalid)]=invalid
        reject(bad+checksum(bad))
    save(lib,path)
    assert path.read_bytes()==patched
