import javax.crypto.*; import javax.crypto.spec.*; import java.security.*; import java.nio.*;
public class GenVector {
  static String hex(byte[] b){StringBuilder s=new StringBuilder();for(byte x:b)s.append(String.format("%02x",x));return s.toString();}
  public static void main(String[] a) throws Exception {
    byte[] key=new byte[16]; for(int i=0;i<16;i++)key[i]=(byte)i;
    byte[] nonce=new byte[12]; for(int i=0;i<12;i++)nonce[i]=(byte)(0xA0+i);
    long ts=1800000000123L; int[] c={3,0,12,7,0,1,2,99};
    ByteBuffer bb=ByteBuffer.allocate(16); bb.putLong(ts); for(int x:c)bb.put((byte)x);
    Cipher ci=Cipher.getInstance("AES/GCM/NoPadding"); ci.init(Cipher.ENCRYPT_MODE,new SecretKeySpec(key,"AES"),new GCMParameterSpec(128,nonce));
    byte[] ct=ci.doFinal(bb.array());
    byte[] id=MessageDigest.getInstance("SHA-256").digest(key);
    System.out.println("ID="+hex(id).substring(0,8)); System.out.println("PLAIN="+hex(bb.array())); System.out.println("FRAME="+hex(nonce)+hex(ct));
  }}
