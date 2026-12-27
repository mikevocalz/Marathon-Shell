// Exercise only loopback, private anonymous memory and the current process.
use std::io;
use std::time::Duration;
use tokio::io::{AsyncReadExt, AsyncWriteExt};
use tokio::net::{TcpListener, TcpStream};

async fn round_trip() -> io::Result<()> {
    let listener = TcpListener::bind(("127.0.0.1", 0)).await?;
    let address = listener.local_addr()?;
    let client = tokio::spawn(async move {
        let mut socket = TcpStream::connect(address).await?;
        socket.write_all(b"ping").await?;
        socket.shutdown().await
    });
    let (mut peer, _) = listener.accept().await?;
    let mut data = [0; 4];
    peer.read_exact(&mut data).await?;
    if &data != b"ping" {
        return Err(io::Error::other("loopback payload mismatch"));
    }
    client.await??;
    Ok(())
}

fn main() -> io::Result<()> {
    let mut page = memmap2::MmapMut::map_anon(4096)?;
    page[..4].copy_from_slice(b"test");
    let page = page.make_read_only()?;
    if &page[..4] != b"test" {
        return Err(io::Error::other("mapped data changed"));
    }
    #[cfg(unix)]
    {
        let process = libloading::os::unix::Library::this();
        // Only check visibility. Never call through an unchecked function pointer.
        unsafe { process.get::<*const ()>(b"getpid\0") }.map_err(io::Error::other)?;
    }
    let runtime = tokio::runtime::Builder::new_current_thread()
        .enable_all()
        .build()?;
    runtime.block_on(async {
        tokio::time::sleep(Duration::from_millis(1)).await;
        tokio::time::timeout(Duration::from_secs(5), round_trip()).await?
    })?;
    runtime.shutdown_timeout(Duration::from_secs(1));
    println!("MARATHON_SERVICE_PROBE_OK");
    Ok(())
}
